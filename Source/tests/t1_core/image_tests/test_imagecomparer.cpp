#include "imagecomparer.h"

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QVector>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool saveImage(const QString& path, const QImage& image)
{
    return image.save(path, "PNG");
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString leftPath = directory.filePath(QStringLiteral("left.png"));
    const QString rightPath = directory.filePath(QStringLiteral("right.png"));
    QImage left(3, 2, QImage::Format_ARGB32);
    left.fill(qRgba(10, 20, 30, 255));
    QImage right = left;
    int failures = 0;
    failures += !require(saveImage(leftPath, left) && saveImage(rightPath, right),
                         "equal image fixtures should be saved");
    QVector<imagecompare::ImageProgress> progress;
    imagecompare::ImageCompareResult result = imagecompare::compareImages(
        leftPath,
        rightPath,
        imagecompare::ImageCompareOptions(),
        imagecompare::CancelCallback(),
        [&progress](const imagecompare::ImageProgress& value) { progress.append(value); });
    failures += !require(result.ok && result.equal && result.sameDimensions
                         && result.differingPixels == 0 && result.totalPixels == 6
                         && result.differenceRegions.isEmpty(),
                         "equal images should compare pixel-equal");
    failures += !require(!progress.isEmpty()
                         && progress.last().rowsProcessed == progress.last().rowsTotal,
                         "complete image comparison should report all rows");

    right.setPixel(1, 0, qRgba(13, 20, 30, 255));
    failures += !require(saveImage(rightPath, right),
                         "changed image fixture should be saved");
    result = imagecompare::compareImages(leftPath, rightPath);
    failures += !require(result.ok && !result.equal && result.differingPixels == 1
                         && result.maxChannelDifference == 3
                         && result.differenceBounds == QRect(1, 0, 1, 1)
                         && result.differenceImage.pixel(1, 0) == qRgba(255, 45, 45, 255),
                         "one changed pixel should produce metrics, bounds and a red mask");
    imagecompare::ImageCompareOptions toleranceOptions;
    toleranceOptions.channelTolerance = 3;
    result = imagecompare::compareImages(leftPath, rightPath, toleranceOptions);
    failures += !require(result.ok && result.equal,
                         "channel tolerance should suppress differences at the threshold");

    right = left;
    right.setPixel(0, 1, qRgba(10, 20, 30, 200));
    saveImage(rightPath, right);
    imagecompare::ImageCompareOptions ignoreAlphaOptions;
    ignoreAlphaOptions.includeAlpha = false;
    result = imagecompare::compareImages(leftPath, rightPath, ignoreAlphaOptions);
    failures += !require(result.ok && result.equal,
                         "disabled alpha comparison should ignore alpha-only changes");
    result = imagecompare::compareImages(leftPath, rightPath);
    failures += !require(result.ok && result.differingPixels == 1
                         && result.maxChannelDifference == 55,
                         "enabled alpha comparison should detect alpha-only changes");

    QImage larger(4, 2, QImage::Format_ARGB32);
    larger.fill(qRgba(10, 20, 30, 255));
    saveImage(rightPath, larger);
    result = imagecompare::compareImages(leftPath, rightPath);
    failures += !require(result.ok && !result.sameDimensions
                         && result.totalPixels == 8 && result.differingPixels == 2
                         && result.differenceRegions == QVector<QRect>({QRect(3, 0, 1, 2)}),
                         "pixels outside the smaller image should form a clipped difference region");
    imagecompare::ImageCompareOptions maximumToleranceOptions;
    maximumToleranceOptions.channelTolerance = 255;
    result = imagecompare::compareImages(leftPath, rightPath, maximumToleranceOptions);
    failures += !require(result.ok && result.differingPixels == 2
                         && result.differenceRegions == QVector<QRect>({QRect(3, 0, 1, 2)}),
                         "missing pixels should remain different and safe at maximum tolerance");

    failures += !require(saveImage(leftPath, left.copy(0, 0, 2, 1))
                         && saveImage(rightPath, left.copy(0, 0, 1, 2)),
                         "cross-shaped fixtures should be written");
    result = imagecompare::compareImages(leftPath, rightPath);
    failures += !require(result.ok && !result.equal && result.totalPixels == 3
                         && result.differingPixels == 2
                         && result.differenceImage.pixel(1, 1) == qRgb(0, 0, 0)
                         && result.differenceImage.pixel(1, 0) == qRgb(255, 45, 45)
                         && result.differenceImage.pixel(0, 1) == qRgb(255, 45, 45),
                         "pixels outside both images must remain background and uncounted");

    int cancelChecks = 0;
    result = imagecompare::compareImages(
        leftPath,
        rightPath,
        imagecompare::ImageCompareOptions(),
        [&cancelChecks]() { return ++cancelChecks >= 3; });
    failures += !require(result.canceled && !result.ok,
                         "cancellation should stop image comparison");
    result = imagecompare::compareImages(
        directory.filePath(QStringLiteral("missing.png")), rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "missing images should return a diagnostic");
    imagecompare::ImageCompareOptions invalidOptions;
    invalidOptions.channelTolerance = 256;
    result = imagecompare::compareImages(leftPath, rightPath, invalidOptions);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "invalid image options should be rejected");

    QImage regionLeft(8, 6, QImage::Format_ARGB32);
    regionLeft.fill(qRgba(20, 30, 40, 255));
    QImage regionRight = regionLeft;
    regionRight.setPixel(1, 1, qRgba(200, 30, 40, 255));
    regionRight.setPixel(2, 2, qRgba(200, 30, 40, 255));
    regionRight.setPixel(7, 5, qRgba(200, 30, 40, 255));
    failures += !require(saveImage(leftPath, regionLeft)
                         && saveImage(rightPath, regionRight),
                         "difference region fixtures should be saved");
    result = imagecompare::compareImages(leftPath, rightPath);
    failures += !require(result.ok && result.differenceRegions.size() == 2
                         && result.differenceRegions.at(0) == QRect(1, 1, 2, 2)
                         && result.differenceRegions.at(1) == QRect(7, 5, 1, 1)
                         && result.differenceRegionBlockWidth == 1
                         && result.regionHeight == 1,
                         "eight-connected pixel regions should be ordered by their first scan position");

    QImage largeLeft(300, 300, QImage::Format_ARGB32);
    largeLeft.fill(qRgba(20, 30, 40, 255));
    QImage largeRight = largeLeft;
    largeRight.setPixel(0, 0, qRgba(200, 30, 40, 255));
    largeRight.setPixel(299, 299, qRgba(200, 30, 40, 255));
    failures += !require(saveImage(leftPath, largeLeft)
                         && saveImage(rightPath, largeRight),
                         "bounded region grid fixtures should be saved");
    result = imagecompare::compareImages(leftPath, rightPath);
    failures += !require(result.ok && result.differenceRegions.size() == 2
                         && result.differenceRegionBlockWidth == 2
                         && result.regionHeight == 2
                         && result.differenceRegions.at(0) == QRect(0, 0, 2, 2)
                         && result.differenceRegions.at(1) == QRect(298, 298, 2, 2),
                         "large images should use a bounded 256 by 256 region grid");
    const QString differencePath = directory.filePath(QStringLiteral("difference.png"));
    QString saveError;
    failures += !require(imagecompare::saveDifferenceImage(
                             differencePath, result.differenceImage, &saveError)
                         && QImage(differencePath) == result.differenceImage,
                         "difference images should save atomically as exact PNG pixels");
    QFile savedDifference(differencePath);
    failures += !require(savedDifference.open(QIODevice::ReadOnly),
                         "saved difference image should be readable");
    const QByteArray savedBytes = savedDifference.readAll();
    savedDifference.close();
    failures += !require(!imagecompare::saveDifferenceImage(
                             differencePath, QImage(), &saveError)
                         && savedDifference.open(QIODevice::ReadOnly)
                         && savedDifference.readAll() == savedBytes,
                         "a failed atomic save should preserve the existing target");

    // V5.4-3: Multi-tile normal-sized image (>512px) via single-pass decode
    {
        QImage multiA(640, 600, QImage::Format_ARGB32);
        multiA.fill(qRgba(15, 25, 35, 255));
        QImage multiB = multiA;
        multiB.setPixel(600, 550, qRgba(240, 25, 35, 255));
        failures += !require(saveImage(leftPath, multiA) && saveImage(rightPath, multiB),
                             "multi-tile single-pass image fixtures should be saved");
        const auto multiRes = imagecompare::compareImages(leftPath, rightPath);
        failures += !require(multiRes.ok && multiRes.differingPixels == 1
                                 && multiRes.differenceBounds == QRect(600, 550, 1, 1)
                                 && !multiRes.differenceImage.isNull(),
                             "single-pass decode should compare multi-tile normal images accurately");
    }

    // F3a-1: Ignore color mask, tolerance, invalid tolerance Chinese error, and samplePixel
    {
        QImage imgA(4, 2, QImage::Format_ARGB32);
        imgA.fill(qRgba(10, 20, 30, 255));
        QImage imgB = imgA;
        imgB.setPixel(1, 0, qRgba(255, 0, 255, 255)); // exact ignore color
        imgB.setPixel(2, 0, qRgba(250, 4, 252, 255)); // near ignore color (max delta 5)
        imgB.setPixel(3, 1, qRgba(10, 200, 30, 255)); // real diff
        failures += !require(saveImage(leftPath, imgA) && saveImage(rightPath, imgB),
                             "ignore color fixtures should be saved");

        imagecompare::ImageCompareOptions igOpts;
        igOpts.ignoreColorEnabled = true;
        igOpts.ignoreColor = qRgba(255, 0, 255, 255);
        igOpts.ignoreTolerance = 0;
        const auto resExact = imagecompare::compareImages(leftPath, rightPath, igOpts);
        failures += !require(resExact.ok && resExact.ignoredPixels == 1
                                 && resExact.differingPixels == 2
                                 && resExact.differenceImage.pixel(1, 0) == qRgba(48, 128, 152, 255),
                             "exact ignore color should exclude matching pixel and tint diff map");

        igOpts.ignoreTolerance = 5;
        const auto resTol = imagecompare::compareImages(leftPath, rightPath, igOpts);
        failures += !require(resTol.ok && resTol.ignoredPixels == 2
                                 && resTol.differingPixels == 1
                                 && resTol.differenceBounds == QRect(3, 1, 1, 1),
                             "ignore tolerance should mask near-matching pixels");

        imagecompare::ImageCompareOptions badIg = igOpts;
        badIg.ignoreTolerance = 256;
        const auto resBad = imagecompare::compareImages(leftPath, rightPath, badIg);
        failures += !require(!resBad.ok && resBad.error.contains(QString::fromUtf8("忽略色通道容差")),
                             "out-of-range ignore tolerance should return Chinese error");

        const auto sSame = imagecompare::samplePixel(imgA, imgB, 0, 0, igOpts);
        const auto sIg = imagecompare::samplePixel(imgA, imgB, 2, 0, igOpts);
        const auto sDiff = imagecompare::samplePixel(imgA, imgB, 3, 1, igOpts);
        const auto sOut = imagecompare::samplePixel(imgA, imgB, 9, 9, igOpts);
        failures += !require(sSame.hasA && sSame.hasB && !sSame.different && !sSame.ignored && sSame.maxDiff == 0,
                             "samplePixel should report equal pixels accurately");
        failures += !require(sIg.ignored && !sIg.different,
                             "samplePixel should mark pixels matching ignore color as ignored");
        failures += !require(sDiff.different && !sDiff.ignored && sDiff.diffG == 180 && sDiff.maxDiff == 180,
                             "samplePixel should report exact per-channel deltas for changed pixels");
        failures += !require(!sOut.hasA && !sOut.hasB,
                             "samplePixel should handle out-of-bounds coordinates safely");
    }

    // V5.8-3: Pixel X/Y offset alignment, Mismatch intensity map, and XOR mode
    {
        QImage baseImg(8, 8, QImage::Format_ARGB32);
        baseImg.fill(qRgba(20, 20, 20, 255));
        baseImg.setPixel(3, 3, qRgba(200, 100, 50, 255));
        QImage shiftedImg(8, 8, QImage::Format_ARGB32);
        shiftedImg.fill(qRgba(20, 20, 20, 255));
        shiftedImg.setPixel(1, 2, qRgba(200, 100, 50, 255));
        failures += !require(saveImage(leftPath, baseImg) && saveImage(rightPath, shiftedImg),
                             "offset fixtures should be saved");

        imagecompare::ImageCompareOptions noOff;
        const auto resNoOff = imagecompare::compareImages(leftPath, rightPath, noOff);
        failures += !require(resNoOff.ok && resNoOff.differingPixels == 2,
                             "without offset, shifted marker should produce 2 differing pixels");

        imagecompare::ImageCompareOptions withOff;
        withOff.offsetX = 2;
        withOff.offsetY = 1;
        const auto resWithOff = imagecompare::compareImages(leftPath, rightPath, withOff);
        const auto sampleAligned = imagecompare::samplePixel(baseImg, shiftedImg, 3, 3, withOff);
        failures += !require(resWithOff.ok && !sampleAligned.different
                             && sampleAligned.colorA == sampleAligned.colorB,
                             "offsetX=2, offsetY=1 should align marker pixel (3,3) with (1,2)");

        imagecompare::ImageCompareOptions xorOpts;
        xorOpts.diffMode = imagecompare::DiffMode::Xor;
        const auto resXor = imagecompare::compareImages(leftPath, rightPath, xorOpts);
        failures += !require(resXor.ok && resXor.differenceImage.pixel(0, 0) == qRgba(0, 0, 0, 255)
                             && resXor.differenceImage.pixel(3, 3) == qRgba(200 ^ 20, 100 ^ 20, 50 ^ 20, 255),
                             "XOR diff mode should produce exact bitwise channel XOR");

        imagecompare::ImageCompareOptions heatOpts;
        heatOpts.diffMode = imagecompare::DiffMode::MismatchIntensity;
        const auto resHeat = imagecompare::compareImages(leftPath, rightPath, heatOpts);
        failures += !require(resHeat.ok && resHeat.differenceImage.pixel(0, 0) == qRgba(12, 16, 26, 255)
                             && qRed(resHeat.differenceImage.pixel(3, 3)) == 255,
                             "Mismatch intensity mode should render dark equal pixels and bright differing pixels");
    }

    if (failures == 0) {
        std::cout << "All image comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
