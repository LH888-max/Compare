#include "imagecomparer.h"

#include "atomicdocumentwriter.h"

#include <QIODevice>
#include <QImageReader>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

int channelDifference(QRgb left, QRgb right, bool includeAlpha)
{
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

QVector<QRect> differenceRegions(QVector<quint8>* changedBlocks,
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
            if (changedBlocks->at(start) != 1) {
                continue;
            }
            changedBlocks->operator[](start) = 2;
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
                        if (changedBlocks->at(neighbor) == 1) {
                            changedBlocks->operator[](neighbor) = 2;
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
    const bool hasLeftTransform = leftRot != 0 || options.leftFlipH || options.leftFlipV;
    const bool hasRightTransform = rightRot != 0 || options.rightFlipH || options.rightFlipV;

    QImageReader sizeReaderA(pathA);
    QImageReader sizeReaderB(pathB);
    sizeReaderA.setAutoTransform(true);
    sizeReaderB.setAutoTransform(true);
    QSize sizeA = sizeReaderA.size();
    QSize sizeB = sizeReaderB.size();
    if (sizeA.isValid() && (sizeReaderA.transformation() & QImageIOHandler::TransformationRotate90)) {
        sizeA.transpose();
    }
    if (sizeB.isValid() && (sizeReaderB.transformation() & QImageIOHandler::TransformationRotate90)) {
        sizeB.transpose();
    }
    if (sizeA.isValid() && (leftRot == 90 || leftRot == 270)) {
        sizeA.transpose();
    }
    if (sizeB.isValid() && (rightRot == 90 || rightRot == 270)) {
        sizeB.transpose();
    }
    if (!sizeA.isValid()) {
        result.error = text("无法读取左侧图像尺寸：") + sizeReaderA.errorString();
        return result;
    }
    if (!sizeB.isValid()) {
        result.error = text("无法读取右侧图像尺寸：") + sizeReaderB.errorString();
        return result;
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }

    result.widthA = sizeA.width();
    result.heightA = sizeA.height();
    result.widthB = sizeB.width();
    result.heightB = sizeB.height();
    result.sameDimensions = sizeA == sizeB;
    const int width = qMax(result.widthA, result.widthB);
    const int height = qMax(result.heightA, result.heightB);
    const quint64 canvasPixels = quint64(width) * height;
    result.totalPixels = quint64(sizeA.width()) * sizeA.height()
        + quint64(sizeB.width()) * sizeB.height()
        - quint64(qMin(sizeA.width(), sizeB.width())) * qMin(sizeA.height(), sizeB.height());
    const int maximumBlockColumns = 256;
    const int maximumBlockRows = 256;
    result.differenceRegionBlockWidth = qMax(1, (width + maximumBlockColumns - 1)
                                                   / maximumBlockColumns);
    result.regionHeight = qMax(1, (height + maximumBlockRows - 1)
                                                    / maximumBlockRows);
    const int blockColumns = width == 0 ? 0
        : (width + result.differenceRegionBlockWidth - 1)
            / result.differenceRegionBlockWidth;
    const int blockRows = height == 0 ? 0
        : (height + result.regionHeight - 1)
            / result.regionHeight;
    QVector<quint8> changedBlocks(blockColumns * blockRows, 0);

    // A full-size mask and single-pass decode avoid re-decoding PNG/JPG/WebP
    // once per 512x512 tile for normal images while preserving bounded tiled
    // decoding for oversized (>64M px) images.
    constexpr quint64 kFullDecodePixelLimit = 64ull * 1024ull * 1024ull;
    const bool createFullDifferenceImage = options.createDifferenceImage
        && canvasPixels <= kFullDecodePixelLimit;
    if (createFullDifferenceImage) {
        result.differenceImage = QImage(width, height, QImage::Format_ARGB32);
        if (result.differenceImage.isNull() && width > 0 && height > 0) {
            result.error = text("无法分配图像差异图所需内存。");
            return result;
        }
        result.differenceImage.fill(qRgba(0, 0, 0, 255));
    }

    const quint64 pixelsA = quint64(result.widthA) * result.heightA;
    const quint64 pixelsB = quint64(result.widthB) * result.heightB;
    const bool decodeOnce = pixelsA <= kFullDecodePixelLimit
        && pixelsB <= kFullDecodePixelLimit;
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
        QImageReader fullReaderA(pathA);
        fullReaderA.setAutoTransform(true);
        fullA = fullReaderA.read().convertToFormat(QImage::Format_ARGB32);
        if (result.widthA > 0 && result.heightA > 0 && fullA.isNull()) {
            result.error = text("无法读取左侧图像：") + fullReaderA.errorString();
            return result;
        }
        if (hasLeftTransform) {
            fullA = applySideTransform(fullA, leftRot, options.leftFlipH, options.leftFlipV);
        }
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        QImageReader fullReaderB(pathB);
        fullReaderB.setAutoTransform(true);
        fullB = fullReaderB.read().convertToFormat(QImage::Format_ARGB32);
        if (result.widthB > 0 && result.heightB > 0 && fullB.isNull()) {
            result.error = text("无法读取右侧图像：") + fullReaderB.errorString();
            return result;
        }
        if (hasRightTransform) {
            fullB = applySideTransform(fullB, rightRot, options.rightFlipH, options.rightFlipV);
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
            QRect tileBRect;
            if (!decodeOnce) {
                QImageReader readerA(pathA);
                QImageReader readerB(pathB);
                readerA.setAutoTransform(true);
                readerB.setAutoTransform(true);
                readerA.setClipRect(tile);
                tileBRect = tile.translated(-options.offsetX, -options.offsetY)
                    .intersected(QRect(0, 0, result.widthB, result.heightB));
                if (!tileBRect.isEmpty()) {
                    readerB.setClipRect(tileBRect);
                    tileB = readerB.read().convertToFormat(QImage::Format_ARGB32);
                }
                tileA = readerA.read().convertToFormat(QImage::Format_ARGB32);
                if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    return result;
                }
                if ((tile.left() < result.widthA && tile.top() < result.heightA
                     && tileA.isNull())
                    || (!tileBRect.isEmpty() && tileB.isNull())) {
                    result.error = text("无法分块读取图像：")
                        + (tileA.isNull() ? readerA.errorString() : readerB.errorString());
                    return result;
                }
            }
            for (int localY = 0; localY < tile.height(); ++localY) {
                const int y = tile.top() + localY;
                const int by = y - options.offsetY;
                const QRgb* rowA = decodeOnce
                    ? (y < fullA.height() ? reinterpret_cast<const QRgb*>(fullA.constScanLine(y)) : 0)
                    : (localY < tileA.height() ? reinterpret_cast<const QRgb*>(tileA.constScanLine(localY)) : 0);
                const QRgb* rowB = nullptr;
                if (by >= 0 && by < result.heightB) {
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
                    ? reinterpret_cast<QRgb*>(result.differenceImage.scanLine(y)) : 0;
                for (int localX = 0; localX < tile.width(); ++localX) {
                    const int x = tile.left() + localX;
                    const int bx = x - options.offsetX;
                    const int srcXA = decodeOnce ? x : localX;
                    const int srcXB = decodeOnce ? bx : (bx - tileBRect.left());
                    const int srcW_A = decodeOnce ? fullA.width() : tileA.width();
                    const int srcW_B = decodeOnce ? fullB.width() : tileB.width();
                    const bool hasA = rowA && srcXA >= 0 && srcXA < srcW_A
                        && x < result.widthA && y < result.heightA;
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
                            differenceRow[x] = qRgba(48, 128, 152, 255);
                        }
                        continue;
                    }
                    const int difference = hasA && hasB
                        ? channelDifference(pixelA, pixelB, options.includeAlpha) : 255;
                    result.maxChannelDifference = qMax(result.maxChannelDifference, difference);
                    const bool isDiff = !hasA || !hasB || difference > options.channelTolerance;
                    if (isDiff) {
                        ++result.differingPixels;
                        changedBlocks[(y / result.regionHeight) * blockColumns
                                      + (x / result.differenceRegionBlockWidth)] = 1;
                        minimumX = qMin(minimumX, x);
                        minimumY = qMin(minimumY, y);
                        maximumX = qMax(maximumX, x);
                        maximumY = qMax(maximumY, y);
                    }
                    if (differenceRow) {
                        if (options.diffMode == DiffMode::MismatchIntensity) {
                            differenceRow[x] = mismatchHeatColor(isDiff ? difference : 0);
                        } else if (options.diffMode == DiffMode::Xor) {
                            const QRgb a = hasA ? pixelA : 0;
                            const QRgb b = hasB ? pixelB : 0;
                            differenceRow[x] = qRgba(qRed(a) ^ qRed(b),
                                                     qGreen(a) ^ qGreen(b),
                                                     qBlue(a) ^ qBlue(b), 255);
                        } else if (isDiff) {
                            differenceRow[x] = qRgba(255, 45, 45, 255);
                        } else {
                            const int gray = qGray(pixelA);
                            differenceRow[x] = qRgba(gray / 4, gray / 4, gray / 4, 255);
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
    result.differenceRegions = differenceRegions(&changedBlocks,
                                                 blockColumns,
                                                 blockRows,
                                                 result.differenceRegionBlockWidth,
                                                 result.regionHeight,
                                                 width,
                                                 height);
    result.equal = result.differingPixels == 0;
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
    if (x < 0 || y < 0) {
        return sample;
    }
    sample.hasA = !left.isNull() && x < left.width() && y < left.height();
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
        sample.diffR = qAbs(qRed(sample.colorA) - qRed(sample.colorB));
        sample.diffG = qAbs(qGreen(sample.colorA) - qGreen(sample.colorB));
        sample.diffB = qAbs(qBlue(sample.colorA) - qBlue(sample.colorB));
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
