#include "imagecomparer.h"

#include "atomicdocumentwriter.h"

#include <QIODevice>
#include <QImageReader>
#include <QRect>
#include <QVector>

#include <algorithm>

namespace imagecompare {
namespace detail {

struct BlockStats {
    quint32 diffCount = 0;
    quint64 diffSum = 0;
    quint8 maxDiff = 0;
};

namespace {

QVector<QRect> clusterMask(QVector<quint8>* mask,
                           int blockColumns,
                           int blockRows,
                           int blockWidth,
                           int blockHeight,
                           int imageWidth,
                           int imageHeight)
{
    QVector<QRect> regions;
    QVector<int> pending;
    for (int blockY = 0; blockY < blockRows; ++blockY) {
        for (int blockX = 0; blockX < blockColumns; ++blockX) {
            const int start = blockY * blockColumns + blockX;
            if (mask->at(start) != 1) {
                continue;
            }
            (*mask)[start] = 2;
            pending.clear();
            pending.append(start);
            int minimumX = blockX;
            int maximumX = blockX;
            int minimumY = blockY;
            int maximumY = blockY;
            for (int index = 0; index < pending.size(); ++index) {
                const int current = pending.at(index);
                const int currentX = current % blockColumns;
                const int currentY = current / blockColumns;
                minimumX = qMin(minimumX, currentX);
                maximumX = qMax(maximumX, currentX);
                minimumY = qMin(minimumY, currentY);
                maximumY = qMax(maximumY, currentY);
                for (int offsetY = -1; offsetY <= 1; ++offsetY) {
                    for (int offsetX = -1; offsetX <= 1; ++offsetX) {
                        const int neighborX = currentX + offsetX;
                        const int neighborY = currentY + offsetY;
                        if ((offsetX == 0 && offsetY == 0)
                            || neighborX < 0 || neighborX >= blockColumns
                            || neighborY < 0 || neighborY >= blockRows) {
                            continue;
                        }
                        const int neighbor = neighborY * blockColumns + neighborX;
                        if (mask->at(neighbor) == 1) {
                            (*mask)[neighbor] = 2;
                            pending.append(neighbor);
                        }
                    }
                }
            }
            const int left = minimumX * blockWidth;
            const int top = minimumY * blockHeight;
            const int right = qMin(imageWidth, (maximumX + 1) * blockWidth);
            const int bottom = qMin(imageHeight, (maximumY + 1) * blockHeight);
            regions.append(QRect(left, top, right - left, bottom - top));
        }
    }
    return regions;
}

} // namespace

void extractDifferenceRegions(const QVector<BlockStats>& blocks,
                              int blockColumns,
                              int blockRows,
                              int blockWidth,
                              int blockHeight,
                              int imageWidth,
                              int imageHeight,
                              QVector<QRect>* regionsOut,
                              QRect* salientBoundsOut)
{
    if (regionsOut) regionsOut->clear();
    if (salientBoundsOut) *salientBoundsOut = QRect();
    const int totalBlocks = blockColumns * blockRows;
    if (totalBlocks <= 0 || blocks.size() < totalBlocks || imageWidth <= 0 || imageHeight <= 0) {
        return;
    }

    QVector<quint8> activeMask(totalBlocks, 0);
    int activeCount = 0;
    for (int i = 0; i < totalBlocks; ++i) {
        if (blocks.at(i).diffCount > 0) {
            activeMask[i] = 1;
            ++activeCount;
        }
    }
    if (activeCount == 0) {
        return;
    }

    QVector<QRect> baseRegions = clusterMask(
        &activeMask, blockColumns, blockRows, blockWidth, blockHeight, imageWidth, imageHeight);

    const quint64 canvasArea = quint64(imageWidth) * quint64(imageHeight);
    quint64 largestArea = 0;
    for (const QRect& r : baseRegions) {
        largestArea = qMax(largestArea, quint64(r.width()) * quint64(r.height()));
    }

    // Detect full-frame noise collapse (e.g., 24 MP JPEG re-save ±1..5 jitter at tol=0):
    // if >=50% blocks are active and the largest connected box covers >=65% of the canvas,
    // separate high-energy salient edits from the background compression noise floor.
    if (activeCount * 2 >= totalBlocks && largestArea * 100 >= canvasArea * 65) {
        QVector<double> meanValues;
        QVector<int> maxValues;
        meanValues.reserve(activeCount);
        maxValues.reserve(activeCount);
        for (int i = 0; i < totalBlocks; ++i) {
            const BlockStats& st = blocks.at(i);
            if (st.diffCount > 0) {
                meanValues.append(static_cast<double>(st.diffSum) / static_cast<double>(st.diffCount));
                maxValues.append(static_cast<int>(st.maxDiff));
            }
        }
        std::sort(meanValues.begin(), meanValues.end());
        std::sort(maxValues.begin(), maxValues.end());
        const int p90Idx = qMin(meanValues.size() - 1, (meanValues.size() * 90) / 100);
        const double p90Mean = meanValues.at(p90Idx);
        const int p90Max = maxValues.at(p90Idx);

        auto trySalient = [&](double meanThresh, int maxThresh) -> QVector<QRect> {
            QVector<quint8> salientMask(totalBlocks, 0);
            int salientCount = 0;
            for (int i = 0; i < totalBlocks; ++i) {
                const BlockStats& st = blocks.at(i);
                if (st.diffCount == 0) continue;
                const double meanDiff = static_cast<double>(st.diffSum) / static_cast<double>(st.diffCount);
                if (meanDiff > meanThresh && static_cast<int>(st.maxDiff) > maxThresh) {
                    salientMask[i] = 1;
                    ++salientCount;
                }
            }
            if (salientCount == 0 || salientCount * 2 >= totalBlocks) {
                return {};
            }
            QVector<QRect> cand = clusterMask(
                &salientMask, blockColumns, blockRows, blockWidth, blockHeight, imageWidth, imageHeight);
            quint64 candArea = 0;
            for (const QRect& r : cand) {
                candArea += quint64(r.width()) * quint64(r.height());
            }
            if (candArea * 2 >= canvasArea) {
                return {};
            }
            return cand;
        };

        QVector<QRect> salient = trySalient(qMax(p90Mean * 3.0, 6.0), qMax(p90Max * 2, 16));
        if (salient.isEmpty()) {
            salient = trySalient(qMax(p90Mean * 2.0, 4.0), qMax(p90Max + 10, 14));
        }
        if (!salient.isEmpty()) {
            QRect bounds;
            for (const QRect& r : salient) {
                bounds = bounds.isNull() ? r : bounds.united(r);
            }
            if (regionsOut) *regionsOut = salient;
            if (salientBoundsOut) *salientBoundsOut = bounds;
            return;
        }
    }

    if (regionsOut) *regionsOut = baseRegions;
}

} // namespace detail
} // namespace imagecompare

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

int channelDifference(QRgb left, QRgb right, bool includeAlpha)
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

bool matchesIgnoreColor(QRgb pixel,
                        const imagecompare::ImageCompareOptions& options)
{
    if (!options.ignoreColorEnabled) {
        return false;
    }
    return channelDifference(pixel, options.ignoreColor, options.includeAlpha)
        <= options.ignoreTolerance;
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

bool prepareReaderForPage(QImageReader* reader, int pageIndex, int* pageCountOut)
{
    reader->setAutoTransform(true);
    const int count = qMax(1, reader->imageCount());
    if (pageCountOut) *pageCountOut = count;
    if (pageIndex < 0 || pageIndex >= count) {
        return false;
    }
    if (count > 1 && pageIndex > 0) {
        if (reader->jumpToImage(pageIndex)) {
            return true;
        }
        for (int step = 0; step < pageIndex; ++step) {
            if (!reader->jumpToNextImage()) {
                QImage skipped;
                if (!reader->read(&skipped)) {
                    return false;
                }
            }
        }
    }
    return true;
}

imagecompare::ImageCompareResult compareSinglePage(const QString& pathA,
                                                   const QString& pathB,
                                                   int pageIndex,
                                                   int pageCountA,
                                                   int pageCountB,
                                                   const imagecompare::ImageCompareOptions& options,
                                                   bool buildDiffImage,
                                                   const imagecompare::CancelCallback& shouldCancel,
                                                   const imagecompare::ProgressCallback& onProgress,
                                                   const QImage* predecodedA = nullptr,
                                                   const QImage* predecodedB = nullptr)
{
    using namespace imagecompare;
    ImageCompareResult result;
    result.pageCountA = pageCountA;
    result.pageCountB = pageCountB;
    result.comparedPageIndex = pageIndex;

    const int leftRot = ((options.leftRotationDeg % 360) + 360) % 360;
    const int rightRot = ((options.rightRotationDeg % 360) + 360) % 360;
    const bool hasLeftTransform = leftRot != 0 || options.leftFlipH || options.leftFlipV;
    const bool hasRightTransform = rightRot != 0 || options.rightFlipH || options.rightFlipV;
    const bool hasPageA = pageIndex < pageCountA;
    const bool hasPageB = pageIndex < pageCountB;

    QSize sizeA(0, 0);
    QSize sizeB(0, 0);
    if (hasPageA) {
        if (predecodedA && !predecodedA->isNull()) {
            sizeA = predecodedA->size();
            if (leftRot == 90 || leftRot == 270) sizeA.transpose();
        } else {
            QImageReader sizeReaderA(pathA);
            if (!prepareReaderForPage(&sizeReaderA, pageIndex, nullptr)) {
                result.error = text("无法定位左侧图像第 %1 页：").arg(pageIndex + 1) + sizeReaderA.errorString();
                return result;
            }
            sizeA = sizeReaderA.size();
            if (sizeA.isValid() && (sizeReaderA.transformation() & QImageIOHandler::TransformationRotate90)) {
                sizeA.transpose();
            }
            if (sizeA.isValid() && (leftRot == 90 || leftRot == 270)) {
                sizeA.transpose();
            }
            if (!sizeA.isValid()) {
                result.error = text("无法读取左侧图像尺寸：") + sizeReaderA.errorString();
                return result;
            }
        }
    }
    if (hasPageB) {
        if (predecodedB && !predecodedB->isNull()) {
            sizeB = predecodedB->size();
            if (rightRot == 90 || rightRot == 270) sizeB.transpose();
        } else {
            QImageReader sizeReaderB(pathB);
            if (!prepareReaderForPage(&sizeReaderB, pageIndex, nullptr)) {
                result.error = text("无法定位右侧图像第 %1 页：").arg(pageIndex + 1) + sizeReaderB.errorString();
                return result;
            }
            sizeB = sizeReaderB.size();
            if (sizeB.isValid() && (sizeReaderB.transformation() & QImageIOHandler::TransformationRotate90)) {
                sizeB.transpose();
            }
            if (sizeB.isValid() && (rightRot == 90 || rightRot == 270)) {
                sizeB.transpose();
            }
            if (!sizeB.isValid()) {
                result.error = text("无法读取右侧图像尺寸：") + sizeReaderB.errorString();
                return result;
            }
        }
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }

    result.widthA = sizeA.width();
    result.heightA = sizeA.height();
    result.widthB = sizeB.width();
    result.heightB = sizeB.height();
    result.sameDimensions = hasPageA && hasPageB && sizeA == sizeB;

    const int effOffX = (hasPageA && hasPageB) ? options.offsetX : 0;
    const int effOffY = (hasPageA && hasPageB) ? options.offsetY : 0;
    const int originX = (hasPageA && hasPageB) ? qMin(0, effOffX) : 0;
    const int originY = (hasPageA && hasPageB) ? qMin(0, effOffY) : 0;
    const int maxX = qMax(hasPageA ? result.widthA : 0, hasPageB ? (effOffX + result.widthB) : 0);
    const int maxY = qMax(hasPageA ? result.heightA : 0, hasPageB ? (effOffY + result.heightB) : 0);
    const int width = qMax(0, maxX - originX);
    const int height = qMax(0, maxY - originY);
    result.canvasOriginX = originX;
    result.canvasOriginY = originY;

    const int ovX0 = qMax(0, effOffX);
    const int ovY0 = qMax(0, effOffY);
    const int ovX1 = qMin(result.widthA, effOffX + result.widthB);
    const int ovY1 = qMin(result.heightA, effOffY + result.heightB);
    const quint64 overlapPixels = (hasPageA && hasPageB)
        ? (quint64(qMax(0, ovX1 - ovX0)) * quint64(qMax(0, ovY1 - ovY0)))
        : 0ull;
    result.totalPixels = quint64(result.widthA) * quint64(result.heightA)
        + quint64(result.widthB) * quint64(result.heightB) - overlapPixels;

    const quint64 canvasPixels = quint64(width) * quint64(height);
    const int maximumBlockColumns = 256;
    const int maximumBlockRows = 256;
    result.differenceRegionBlockWidth = qMax(1, (width + maximumBlockColumns - 1) / maximumBlockColumns);
    result.regionHeight = qMax(1, (height + maximumBlockRows - 1) / maximumBlockRows);
    const int blockColumns = width == 0 ? 0
        : (width + result.differenceRegionBlockWidth - 1) / result.differenceRegionBlockWidth;
    const int blockRows = height == 0 ? 0
        : (height + result.regionHeight - 1) / result.regionHeight;
    QVector<detail::BlockStats> blockStats(blockColumns * blockRows);

    constexpr quint64 kFullDecodePixelLimit = 64ull * 1024ull * 1024ull;
    const bool createFullDifferenceImage = buildDiffImage && canvasPixels <= kFullDecodePixelLimit;
    if (createFullDifferenceImage) {
        result.differenceImage = QImage(width, height, QImage::Format_ARGB32);
        if (result.differenceImage.isNull() && width > 0 && height > 0) {
            result.error = text("无法分配图像差异图所需内存。");
            return result;
        }
        result.differenceImage.fill(qRgba(0, 0, 0, 255));
    }

    const quint64 pixelsA = quint64(result.widthA) * quint64(result.heightA);
    const quint64 pixelsB = quint64(result.widthB) * quint64(result.heightB);
    const bool decodeOnce = pixelsA <= kFullDecodePixelLimit && pixelsB <= kFullDecodePixelLimit;
    if (!decodeOnce && (hasLeftTransform || hasRightTransform)) {
        result.error = text("超大图像暂不支持单侧旋转或翻转实时像素比对，请先恢复 0° 且不翻转。");
        return result;
    }
    QImage fullA;
    QImage fullB;
    if (decodeOnce) {
        if (QImageReader::allocationLimit() > 0 && QImageReader::allocationLimit() < 512) {
            QImageReader::setAllocationLimit(512);
        }
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        if (hasPageA && result.widthA > 0 && result.heightA > 0) {
            if (predecodedA && !predecodedA->isNull()) {
                fullA = predecodedA->format() == QImage::Format_ARGB32
                    ? *predecodedA : predecodedA->convertToFormat(QImage::Format_ARGB32);
            } else {
                QImageReader fullReaderA(pathA);
                prepareReaderForPage(&fullReaderA, pageIndex, nullptr);
                fullA = fullReaderA.read().convertToFormat(QImage::Format_ARGB32);
                if (fullA.isNull()) {
                    result.error = text("无法读取左侧图像：") + fullReaderA.errorString();
                    return result;
                }
            }
            if (hasLeftTransform) {
                fullA = applySideTransform(fullA, leftRot, options.leftFlipH, options.leftFlipV);
            }
        }
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        if (hasPageB && result.widthB > 0 && result.heightB > 0) {
            if (predecodedB && !predecodedB->isNull()) {
                fullB = predecodedB->format() == QImage::Format_ARGB32
                    ? *predecodedB : predecodedB->convertToFormat(QImage::Format_ARGB32);
            } else {
                QImageReader fullReaderB(pathB);
                prepareReaderForPage(&fullReaderB, pageIndex, nullptr);
                fullB = fullReaderB.read().convertToFormat(QImage::Format_ARGB32);
                if (fullB.isNull()) {
                    result.error = text("无法读取右侧图像：") + fullReaderB.errorString();
                    return result;
                }
            }
            if (hasRightTransform) {
                fullB = applySideTransform(fullB, rightRot, options.rightFlipH, options.rightFlipV);
            }
        }
    }

    ImageProgress progress;
    progress.rowsTotal = height;
    int minimumX = width;
    int minimumY = height;
    int maximumX = -1;
    int maximumY = -1;
    const int tileSize = 512;
    for (int tileTop = 0; tileTop < height; tileTop += tileSize) {
        for (int tileLeft = 0; tileLeft < width; tileLeft += tileSize) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                return result;
            }
            const QRect tile(tileLeft, tileTop,
                             qMin(tileSize, width - tileLeft),
                             qMin(tileSize, height - tileTop));
            QImage tileA;
            QImage tileB;
            QRect tileARect;
            QRect tileBRect;
            if (!decodeOnce) {
                if (hasPageA) {
                    tileARect = tile.translated(originX, originY)
                        .intersected(QRect(0, 0, result.widthA, result.heightA));
                    if (!tileARect.isEmpty()) {
                        QImageReader readerA(pathA);
                        prepareReaderForPage(&readerA, pageIndex, nullptr);
                        readerA.setClipRect(tileARect);
                        tileA = readerA.read().convertToFormat(QImage::Format_ARGB32);
                        if (tileA.isNull()) {
                            result.error = text("无法分块读取图像：") + readerA.errorString();
                            return result;
                        }
                    }
                }
                if (hasPageB) {
                    tileBRect = tile.translated(originX - effOffX, originY - effOffY)
                        .intersected(QRect(0, 0, result.widthB, result.heightB));
                    if (!tileBRect.isEmpty()) {
                        QImageReader readerB(pathB);
                        prepareReaderForPage(&readerB, pageIndex, nullptr);
                        readerB.setClipRect(tileBRect);
                        tileB = readerB.read().convertToFormat(QImage::Format_ARGB32);
                        if (tileB.isNull()) {
                            result.error = text("无法分块读取图像：") + readerB.errorString();
                            return result;
                        }
                    }
                }
                if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    return result;
                }
            }
            for (int localY = 0; localY < tile.height(); ++localY) {
                const int cy = tile.top() + localY;
                const int ay = cy + originY;
                const int by = ay - effOffY;
                const QRgb* rowA = nullptr;
                if (hasPageA && ay >= 0 && ay < result.heightA) {
                    if (decodeOnce) {
                        rowA = ay < fullA.height() ? reinterpret_cast<const QRgb*>(fullA.constScanLine(ay)) : nullptr;
                    } else if (!tileA.isNull() && ay >= tileARect.top() && ay <= tileARect.bottom()) {
                        const int localAY = ay - tileARect.top();
                        if (localAY >= 0 && localAY < tileA.height()) {
                            rowA = reinterpret_cast<const QRgb*>(tileA.constScanLine(localAY));
                        }
                    }
                }
                const QRgb* rowB = nullptr;
                if (hasPageB && by >= 0 && by < result.heightB) {
                    if (decodeOnce) {
                        rowB = by < fullB.height() ? reinterpret_cast<const QRgb*>(fullB.constScanLine(by)) : nullptr;
                    } else if (!tileB.isNull() && by >= tileBRect.top() && by <= tileBRect.bottom()) {
                        const int localBY = by - tileBRect.top();
                        if (localBY >= 0 && localBY < tileB.height()) {
                            rowB = reinterpret_cast<const QRgb*>(tileB.constScanLine(localBY));
                        }
                    }
                }
                QRgb* differenceRow = createFullDifferenceImage
                    ? reinterpret_cast<QRgb*>(result.differenceImage.scanLine(cy)) : nullptr;
                const int srcW_A = decodeOnce ? fullA.width() : tileA.width();
                const int srcW_B = decodeOnce ? fullB.width() : tileB.width();
                const int blkRowOff = (cy / result.regionHeight) * blockColumns;
                for (int localX = 0; localX < tile.width(); ++localX) {
                    const int cx = tile.left() + localX;
                    const int ax = cx + originX;
                    const int bx = ax - effOffX;
                    const int srcXA = decodeOnce ? ax : (ax - tileARect.left());
                    const int srcXB = decodeOnce ? bx : (bx - tileBRect.left());
                    const bool hasA = rowA && ax >= 0 && ax < result.widthA
                        && srcXA >= 0 && srcXA < srcW_A;
                    const bool hasB = rowB && bx >= 0 && bx < result.widthB
                        && srcXB >= 0 && srcXB < srcW_B;
                    if (!hasA && !hasB) continue;
                    const QRgb pixelA = hasA ? rowA[srcXA] : 0;
                    const QRgb pixelB = hasB ? rowB[srcXB] : 0;
                    const bool isIgnored = options.ignoreColorEnabled
                        && ((hasA && matchesIgnoreColor(pixelA, options))
                            || (hasB && matchesIgnoreColor(pixelB, options)));
                    if (isIgnored) {
                        ++result.ignoredPixels;
                        if (differenceRow) {
                            differenceRow[cx] = qRgba(48, 128, 152, 255);
                        }
                        continue;
                    }
                    const int difference = hasA && hasB
                        ? channelDifference(pixelA, pixelB, options.includeAlpha) : 255;
                    result.maxChannelDifference = qMax(result.maxChannelDifference, difference);
                    const bool isDiff = !hasA || !hasB || difference > options.channelTolerance;
                    if (isDiff) {
                        ++result.differingPixels;
                        detail::BlockStats& blk = blockStats[blkRowOff + (cx / result.differenceRegionBlockWidth)];
                        ++blk.diffCount;
                        blk.diffSum += static_cast<quint64>(difference);
                        if (static_cast<quint8>(qMin(255, difference)) > blk.maxDiff) {
                            blk.maxDiff = static_cast<quint8>(qMin(255, difference));
                        }
                        minimumX = qMin(minimumX, cx);
                        minimumY = qMin(minimumY, cy);
                        maximumX = qMax(maximumX, cx);
                        maximumY = qMax(maximumY, cy);
                    }
                    if (differenceRow) {
                        if (options.diffMode == DiffMode::MismatchIntensity) {
                            differenceRow[cx] = mismatchHeatColor(isDiff ? difference : 0);
                        } else if (options.diffMode == DiffMode::Xor) {
                            if (options.includeAlpha && hasA && hasB
                                && qAlpha(pixelA) == 0 && qAlpha(pixelB) == 0) {
                                differenceRow[cx] = qRgba(0, 0, 0, 255);
                            } else {
                                const QRgb a = hasA ? pixelA : 0;
                                const QRgb b = hasB ? pixelB : 0;
                                differenceRow[cx] = qRgba(qRed(a) ^ qRed(b),
                                                          qGreen(a) ^ qGreen(b),
                                                          qBlue(a) ^ qBlue(b), 255);
                            }
                        } else if (isDiff) {
                            differenceRow[cx] = qRgba(255, 45, 45, 255);
                        } else if (difference > 0) {
                            differenceRow[cx] = qRgba(59, 130, 246, 255);
                        } else {
                            const int gray = qGray(pixelA);
                            const int bright = qBound(48, gray / 2 + 96, 232);
                            differenceRow[cx] = qRgba(bright, bright, bright, 255);
                        }
                    }
                }
            }
        }
        progress.rowsProcessed = qMin(height, tileTop + tileSize);
        if (onProgress) {
            onProgress(progress);
        }
    }

    if (maximumX >= 0) {
        result.differenceBounds = QRect(minimumX,
                                        minimumY,
                                        maximumX - minimumX + 1,
                                        maximumY - minimumY + 1);
    }
    QRect salientBounds;
    detail::extractDifferenceRegions(blockStats,
                                     blockColumns,
                                     blockRows,
                                     result.differenceRegionBlockWidth,
                                     result.regionHeight,
                                     width,
                                     height,
                                     &result.differenceRegions,
                                     &salientBounds);
    if (!salientBounds.isNull()) {
        result.differenceBounds = salientBounds;
    }
    result.differingPercent = result.totalPixels > 0
        ? (100.0 * static_cast<double>(result.differingPixels) / static_cast<double>(result.totalPixels))
        : 0.0;
    result.equal = (result.differingPixels == 0 && hasPageA && hasPageB);
    result.ok = true;
    return result;
}

} // namespace

namespace imagecompare {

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
        result.error = text("图像通道容差必须在 0 到 255 之间。");
        return result;
    }
    if (options.ignoreTolerance < 0 || options.ignoreTolerance > 255) {
        result.error = text("忽略色通道容差必须在 0 到 255 之间。");
        return result;
    }
    const int leftRot = ((options.leftRotationDeg % 360) + 360) % 360;
    const int rightRot = ((options.rightRotationDeg % 360) + 360) % 360;
    if ((leftRot % 90) != 0 || (rightRot % 90) != 0) {
        result.error = text("单侧旋转角度必须为 0°、90°、180° 或 270°。");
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
        result.error = text("无法读取左侧图像尺寸：") + probeA.errorString();
        return result;
    }
    if (!probeSizeB.isValid()) {
        result.error = text("无法读取右侧图像尺寸：") + probeB.errorString();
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

    for (int p = 0; p < maxPages; ++p) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        QImage frameA;
        QImage frameB;
        if (useSeqStream) {
            if (p < pageCountA) {
                if (p > 0) seqReaderA.jumpToImage(p);
                frameA = seqReaderA.read();
                if (frameA.isNull()) {
                    result.error = text("无法读取左侧图像第 %1 页：").arg(p + 1) + seqReaderA.errorString();
                    return result;
                }
            }
            if (p < pageCountB) {
                if (p > 0) seqReaderB.jumpToImage(p);
                frameB = seqReaderB.read();
                if (frameB.isNull()) {
                    result.error = text("无法读取右侧图像第 %1 页：").arg(p + 1) + seqReaderB.errorString();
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
    if (sample.hasA && sample.hasB) {
        const bool transparentZero = options.includeAlpha
            && (qAlpha(sample.colorA) == 0 || qAlpha(sample.colorB) == 0);
        sample.diffR = transparentZero ? 0 : qAbs(qRed(sample.colorA) - qRed(sample.colorB));
        sample.diffG = transparentZero ? 0 : qAbs(qGreen(sample.colorA) - qGreen(sample.colorB));
        sample.diffB = transparentZero ? 0 : qAbs(qBlue(sample.colorA) - qBlue(sample.colorB));
        sample.diffA = qAbs(qAlpha(sample.colorA) - qAlpha(sample.colorB));
        sample.maxDiff = channelDifference(sample.colorA, sample.colorB, options.includeAlpha);
    } else {
        sample.diffR = 255;
        sample.diffG = 255;
        sample.diffB = 255;
        sample.diffA = options.includeAlpha ? 255 : 0;
        sample.maxDiff = 255;
    }
    sample.ignored = options.ignoreColorEnabled
        && ((sample.hasA && matchesIgnoreColor(sample.colorA, options))
            || (sample.hasB && matchesIgnoreColor(sample.colorB, options)));
    sample.different = !sample.ignored
        && (!sample.hasA || !sample.hasB || sample.maxDiff > options.channelTolerance);
    return sample;
}

bool saveDifferenceImage(const QString& path,
                         const QImage& image,
                         QString* error)
{
    if (path.trimmed().isEmpty() || image.isNull()) {
        if (error) {
            *error = text("差异图或保存路径无效。");
        }
        return false;
    }
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&image](QIODevice& output, QString* streamErr) {
            if (!image.save(&output, "PNG")) {
                if (streamErr) {
                    *streamErr = text("PNG 图像编码失败。");
                }
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        if (error) {
            *error = text("无法保存 PNG 差异图：") + writeErr;
        }
        return false;
    }
    return true;
}

} // namespace imagecompare
