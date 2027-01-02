#include "imagecomparer.h"
#include "imagestream_win.h"
#include "imagealign.h"
#include "imagemetadata.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QImageReader>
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

    // v6.2.0-3: Auto-align pyramid, single-side rotation/flip in pixel diff, and bounded EXIF/ICC metadata
    {
        // 1. Multi-scale auto-alignment with known (dx=14, dy=-9) shift
        QImage texA(120, 90, QImage::Format_ARGB32);
        texA.fill(qRgba(28, 34, 46, 255));
        for (int y = 20; y < 70; ++y) {
            for (int x = 25; x < 95; ++x) {
                texA.setPixel(x, y, qRgba(40 + ((x * 5) % 180), 50 + ((y * 7) % 160), ((x + y) * 3) % 255, 255));
            }
        }
        const int shiftX = 14;
        const int shiftY = -9;
        QImage texB(120, 90, QImage::Format_ARGB32);
        texB.fill(qRgba(28, 34, 46, 255));
        for (int y = 0; y < texB.height(); ++y) {
            for (int x = 0; x < texB.width(); ++x) {
                const int sx = x + shiftX;
                const int sy = y + shiftY;
                if (sx >= 0 && sx < texA.width() && sy >= 0 && sy < texA.height()) {
                    texB.setPixel(x, y, texA.pixel(sx, sy));
                }
            }
        }
        const auto aligned = imagecompare::autoAlignOffset(texA, texB, 64);
        failures += !require(aligned.ok && !aligned.canceled
                                 && aligned.offsetX == shiftX && aligned.offsetY == shiftY
                                 && aligned.confidence > 0.9,
                             "autoAlignOffset should recover exact (14, -9) shift with high confidence");

        // Degenerate shift guard: small feature near corner must not be pushed out of overlap
        QImage cornerA(64, 64, QImage::Format_ARGB32);
        cornerA.fill(qRgba(20, 20, 20, 255));
        QImage cornerB = cornerA;
        for (int y = 10; y < 24; ++y) {
            for (int x = 10; x < 24; ++x) {
                cornerA.setPixel(x, y, qRgba(220, 40 + x * 4, 80 + y * 3, 255));
                cornerB.setPixel(x - 6, y - 4, qRgba(220, 40 + x * 4, 80 + y * 3, 255));
            }
        }
        const auto cornerAlign = imagecompare::autoAlignOffset(cornerA, cornerB, 32);
        failures += !require(cornerAlign.ok && cornerAlign.offsetX == 6 && cornerAlign.offsetY == 4,
                             "autoAlignOffset should not falsely push corner feature out of overlap");

        const auto sameAlign = imagecompare::autoAlignOffset(texA, texA, 64);
        failures += !require(sameAlign.ok && sameAlign.offsetX == 0 && sameAlign.offsetY == 0,
                             "identical images should auto-align to (0, 0)");

        const auto canceledAlign = imagecompare::autoAlignOffset(texA, texB, 64, []() { return true; });
        failures += !require(canceledAlign.canceled && !canceledAlign.ok,
                             "autoAlignOffset should respect cancellation callback");

        const auto nullAlign = imagecompare::autoAlignOffset(QImage(), texB, 64);
        failures += !require(!nullAlign.ok && !nullAlign.error.isEmpty(),
                             "autoAlignOffset should reject empty images with Chinese error");

        // 2. Single-side rotation & flip participating in real pixel comparison
        QImage asymA(60, 40, QImage::Format_ARGB32);
        asymA.fill(qRgba(18, 24, 36, 255));
        for (int y = 4; y < 20; ++y) {
            for (int x = 6; x < 28; ++x) {
                asymA.setPixel(x, y, qRgba(10 + x * 6, 30 + y * 8, 200, 255));
            }
        }
        const QImage rot90B = imagecompare::applySideTransform(asymA, 90, false, false);
        const QImage flipHB = imagecompare::applySideTransform(asymA, 0, true, false);
        const QString rotLeftPath = directory.filePath(QStringLiteral("rot_left.png"));
        const QString rotRightPath = directory.filePath(QStringLiteral("rot_right.png"));
        const QString flipRightPath = directory.filePath(QStringLiteral("flip_right.png"));
        asymA.setDotsPerMeterX(11811); // ~300 DPI
        asymA.setDotsPerMeterY(11811);
        failures += !require(saveImage(rotLeftPath, asymA)
                                 && saveImage(rotRightPath, rot90B)
                                 && saveImage(flipRightPath, flipHB),
                             "rotation/flip fixtures should be saved");

        const auto noRotRes = imagecompare::compareImages(rotLeftPath, rotRightPath);
        failures += !require(noRotRes.ok && !noRotRes.sameDimensions && !noRotRes.equal,
                             "unrotated 90-deg image should differ in dimensions and pixels");

        imagecompare::ImageCompareOptions rotOpts;
        rotOpts.rightRotationDeg = 270;
        const auto fixedRotRes = imagecompare::compareImages(rotLeftPath, rotRightPath, rotOpts);
        failures += !require(fixedRotRes.ok && fixedRotRes.sameDimensions && fixedRotRes.equal
                                 && fixedRotRes.differingPixels == 0,
                             "rightRotationDeg=270 should align 90-deg rotated image to zero pixel diff");

        imagecompare::ImageCompareOptions flipOpts;
        flipOpts.rightFlipH = true;
        const auto fixedFlipRes = imagecompare::compareImages(rotLeftPath, flipRightPath, flipOpts);
        failures += !require(fixedFlipRes.ok && fixedFlipRes.equal && fixedFlipRes.differingPixels == 0,
                             "rightFlipH=true should align horizontally flipped image to zero pixel diff");

        imagecompare::ImageCompareOptions badRotOpts;
        badRotOpts.leftRotationDeg = 45;
        const auto badRotRes = imagecompare::compareImages(rotLeftPath, rotRightPath, badRotOpts);
        failures += !require(!badRotRes.ok && badRotRes.error.contains(QString::fromUtf8("单侧旋转角度")),
                             "non-90-degree side rotation should be rejected with Chinese diagnostic");

        // 3. Metadata, EXIF, ICC, and malformed-buffer boundary safety
        const auto pngMeta = imagecompare::readImageMetadata(rotLeftPath, asymA);
        failures += !require(pngMeta.valid && pngMeta.width == 60 && pngMeta.height == 40
                                 && pngMeta.format == QStringLiteral("PNG")
                                 && pngMeta.bitDepth == 32 && pngMeta.dpiX == 300 && pngMeta.dpiY == 300,
                             "readImageMetadata should extract PNG dimensions, format, bit depth and DPI");

        // Build synthetic JPEG APP1 EXIF (Little-Endian) and verify all tags
        QByteArray tiff(134, '\0');
        auto put16 = [&tiff](int off, quint16 v) {
            tiff[off] = char(v & 0xFF);
            tiff[off + 1] = char((v >> 8) & 0xFF);
        };
        auto put32 = [&tiff](int off, quint32 v) {
            tiff[off] = char(v & 0xFF);
            tiff[off + 1] = char((v >> 8) & 0xFF);
            tiff[off + 2] = char((v >> 16) & 0xFF);
            tiff[off + 3] = char((v >> 24) & 0xFF);
        };
        tiff[0] = 'I'; tiff[1] = 'I';
        put16(2, 42);
        put32(4, 8);
        put16(8, 5); // 5 IFD0 entries
        auto putEntry = [&](int idx, quint16 tag, quint16 type, quint32 cnt, quint32 val) {
            const int o = 10 + idx * 12;
            put16(o, tag); put16(o + 2, type); put32(o + 4, cnt); put32(o + 8, val);
        };
        putEntry(0, 0x010F, 2, 6, 74);  // Make = "Canon"
        putEntry(1, 0x0110, 2, 7, 80);  // Model = "EOS R5"
        putEntry(2, 0x0112, 3, 1, 6);   // Orientation = 6 (90 CW)
        putEntry(3, 0x011A, 5, 1, 88);  // XResolution = 300/1
        putEntry(4, 0x8769, 4, 1, 96);  // ExifIFD
        tiff.replace(74, 6, QByteArray("Canon\0", 6));
        tiff.replace(80, 7, QByteArray("EOS R5\0", 7));
        put32(88, 300); put32(92, 1);
        put16(96, 1); // 1 ExifIFD entry
        put16(98, 0x9003); put16(100, 2); put32(102, 20); put32(106, 114);
        tiff.replace(114, 20, QByteArray("2026:12:10 21:00:00\0", 20));

        QByteArray fakeJpeg;
        fakeJpeg.append("\xFF\xD8\xFF\xE1", 4);
        const quint16 app1Len = static_cast<quint16>(2 + 6 + tiff.size());
        fakeJpeg.append(char((app1Len >> 8) & 0xFF));
        fakeJpeg.append(char(app1Len & 0xFF));
        fakeJpeg.append("Exif\0\0", 6);
        fakeJpeg.append(tiff);

        imagecompare::ImageMetadata exifMeta;
        imagecompare::parseExifFromBuffer(fakeJpeg, &exifMeta);
        failures += !require(exifMeta.cameraModel == QStringLiteral("Canon EOS R5")
                                 && exifMeta.exifDateTime == QStringLiteral("2026:12:10 21:00:00")
                                 && exifMeta.exifOrientation.contains(QStringLiteral("(6)"))
                                 && exifMeta.dpiX == 300,
                             "parseExifFromBuffer should decode JPEG APP1 EXIF tags accurately");

        // Synthetic JPEG APP2 ICC_PROFILE with ASCII desc "Display P3"
        QByteArray icc(168, '\0');
        auto putBe32 = [&icc](int off, quint32 v) {
            icc[off] = char((v >> 24) & 0xFF);
            icc[off + 1] = char((v >> 16) & 0xFF);
            icc[off + 2] = char((v >> 8) & 0xFF);
            icc[off + 3] = char(v & 0xFF);
        };
        putBe32(128, 1);
        icc.replace(132, 4, "desc");
        putBe32(136, 144);
        putBe32(140, 24);
        icc.replace(144, 4, "desc");
        putBe32(152, 11);
        icc.replace(156, 11, QByteArray("Display P3\0", 11));
        QByteArray fakeIccJpeg;
        fakeIccJpeg.append("\xFF\xD8\xFF\xE2", 4);
        const quint16 app2Len = static_cast<quint16>(2 + 12 + 2 + icc.size());
        fakeIccJpeg.append(char((app2Len >> 8) & 0xFF));
        fakeIccJpeg.append(char(app2Len & 0xFF));
        fakeIccJpeg.append("ICC_PROFILE\0", 12);
        fakeIccJpeg.append("\x01\x01", 2);
        fakeIccJpeg.append(icc);
        imagecompare::parseColorSpaceFromBuffer(fakeIccJpeg, &exifMeta);
        failures += !require(exifMeta.colorSpace == QStringLiteral("Display P3"),
                             "parseColorSpaceFromBuffer should decode ICC profile description");

        // Malformed / truncated / cyclic EXIF & ICC buffers must never crash
        imagecompare::ImageMetadata malformedMeta;
        QByteArray cyclicTiff(32, '\0');
        cyclicTiff[0] = 'I'; cyclicTiff[1] = 'I';
        cyclicTiff[2] = 42; cyclicTiff[4] = 8;
        cyclicTiff[8] = char(0xFF); cyclicTiff[9] = char(0xFF); // absurd entry count
        cyclicTiff[10] = 0x69; cyclicTiff[11] = char(0x87);     // ExifIFD self-loop
        cyclicTiff[12] = 4; cyclicTiff[14] = 1; cyclicTiff[18] = 8;
        imagecompare::parseExifFromBuffer(cyclicTiff, &malformedMeta);
        imagecompare::parseExifFromBuffer(QByteArray("\xFF\xD8\xFF\xE1\x00\x04\x00\x00", 8), &malformedMeta);
        imagecompare::parseColorSpaceFromBuffer(QByteArray("\x89PNG\r\n\x1a\n\xFF\xFF\xFF\xFFiCCP", 16), &malformedMeta);
        failures += !require(malformedMeta.exifDateTime.isEmpty(),
                             "malformed EXIF and ICC buffers should fail safely without crashing");
    }

    // v6.6.0-2: transparent alpha==0 hidden RGB ignore, offset union canvas + ratio,
    // and noisy full-frame saliency region separation (24 MP photo tolerance=0 fix).
    {
        QImage alphaA(20, 20, QImage::Format_ARGB32);
        QImage alphaB(20, 20, QImage::Format_ARGB32);
        alphaA.fill(qRgba(255, 10, 20, 0));
        alphaB.fill(qRgba(5, 240, 180, 0));
        const QString aPath = directory.filePath(QStringLiteral("alpha0_a.png"));
        const QString bPath = directory.filePath(QStringLiteral("alpha0_b.png"));
        failures += !require(alphaA.save(aPath, "PNG") && alphaB.save(bPath, "PNG"),
                             "alpha0 fixtures should be saved");
        const auto alphaRes = imagecompare::compareImages(aPath, bPath);
        const auto alphaSample = imagecompare::samplePixel(alphaA, alphaB, 5, 5);
        failures += !require(alphaRes.ok && alphaRes.equal && alphaRes.differingPixels == 0
                             && !alphaSample.different && alphaSample.maxDiff == 0,
                             "alpha==0 pixels with hidden RGB differences must compare equal");

        // Offset union canvas & percentage invariant (positive + negative offsets must not crop B)
        QImage offA(20, 20, QImage::Format_ARGB32);
        QImage offB(20, 20, QImage::Format_ARGB32);
        offA.fill(qRgba(100, 100, 100, 255));
        offB.fill(qRgba(100, 100, 100, 255));
        const QString oPathA = directory.filePath(QStringLiteral("off_a.png"));
        const QString oPathB = directory.filePath(QStringLiteral("off_b.png"));
        failures += !require(offA.save(oPathA, "PNG") && offB.save(oPathB, "PNG"),
                             "offset fixtures should be saved");
        imagecompare::ImageCompareOptions posOff;
        posOff.offsetX = 10;
        posOff.offsetY = 0;
        const auto posRes = imagecompare::compareImages(oPathA, oPathB, posOff);
        // Overlap is 10x20 = 200, union is 400 + 400 - 200 = 600, diff is 400 (200 left-only + 200 right-only)
        failures += !require(posRes.ok && posRes.totalPixels == 600
                             && posRes.differingPixels == 400
                             && posRes.differenceImage.width() == 30
                             && posRes.differingPercent > 66.0 && posRes.differingPercent < 67.0,
                             "positive offset must not crop B overhang and must compute exact union totalPixels");
        imagecompare::ImageCompareOptions negOff;
        negOff.offsetX = -10;
        negOff.offsetY = -5;
        const auto negRes = imagecompare::compareImages(oPathA, oPathB, negOff);
        failures += !require(negRes.ok && negRes.canvasOriginX == -10 && negRes.canvasOriginY == -5
                             && negRes.differenceImage.width() == 30 && negRes.differenceImage.height() == 25
                             && negRes.differingPixels <= negRes.totalPixels,
                             "negative offset must expand union canvas cleanly without cropping");
        const auto negSample = imagecompare::samplePixel(offA, offB, -5, -2, negOff);
        failures += !require(!negSample.hasA && negSample.hasB,
                             "samplePixel must support negative coordinates in shifted B overhang");

        // Noisy photo with ±2 widespread jitter + localized strong edit at tol=0
        QImage noisyA(256, 256, QImage::Format_ARGB32);
        QImage noisyB(256, 256, QImage::Format_ARGB32);
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                noisyA.setPixel(x, y, qRgba(120, 120, 120, 255));
                const int jitter = ((x + y) % 2 == 0) ? 2 : -1;
                noisyB.setPixel(x, y, qRgba(120 + jitter, 120, 120, 255));
            }
        }
        for (int y = 200; y < 224; ++y) {
            for (int x = 200; x < 224; ++x) {
                noisyB.setPixel(x, y, qRgba(240, 20, 20, 255));
            }
        }
        const QString nPathA = directory.filePath(QStringLiteral("noisy_a.png"));
        const QString nPathB = directory.filePath(QStringLiteral("noisy_b.png"));
        failures += !require(noisyA.save(nPathA, "PNG") && noisyB.save(nPathB, "PNG"),
                             "noisy saliency fixtures should be saved");
        const auto noisyRes = imagecompare::compareImages(nPathA, nPathB);
        failures += !require(noisyRes.ok && !noisyRes.equal
                             && !noisyRes.differenceRegions.isEmpty()
                             && noisyRes.differenceBounds.width() < 64
                             && noisyRes.differenceBounds.height() < 64
                             && noisyRes.differenceBounds.contains(QPoint(210, 210)),
                             "widespread ±2 noise with localized edit must isolate salient box instead of full-frame box");

        // v6.7.0-4: Two-color layered diff map (red = significant diff, blue = within-tolerance diff, bright gray = identical)
        QImage layerA(4, 4, QImage::Format_ARGB32);
        QImage layerB(4, 4, QImage::Format_ARGB32);
        layerA.fill(qRgba(100, 100, 100, 255));
        layerB.fill(qRgba(100, 100, 100, 255));
        layerB.setPixel(1, 0, qRgba(105, 100, 100, 255)); // diff = 5 (within tol=10 -> blue)
        layerB.setPixel(2, 0, qRgba(200, 100, 100, 255)); // diff = 100 (above tol=10 -> red)
        const QString lPathA = directory.filePath(QStringLiteral("layer_a.png"));
        const QString lPathB = directory.filePath(QStringLiteral("layer_b.png"));
        failures += !require(layerA.save(lPathA, "PNG") && layerB.save(lPathB, "PNG"),
                             "layered diff map fixtures should be saved");
        imagecompare::ImageCompareOptions layerOpts;
        layerOpts.channelTolerance = 10;
        const auto layerRes = imagecompare::compareImages(lPathA, lPathB, layerOpts);
        failures += !require(layerRes.ok && !layerRes.equal
                                 && layerRes.differenceImage.pixel(2, 0) == qRgba(255, 45, 45, 255)
                                 && layerRes.differenceImage.pixel(1, 0) == qRgba(59, 130, 246, 255)
                                 && qRed(layerRes.differenceImage.pixel(0, 0)) > 100,
                             "layered diff map must render red for significant diff, blue for within-tolerance diff, and bright gray for equal");
    }

    // v7.8.0 Track D: True R/G/B/A independent channel diff + CIE Lab perceptual tolerance & 1px AA denoiser
    {
        // 1. Red-only change: Red channel must detect exact diff, while G/B/A must report equal==true && differingPixels==0
        QImage chA(10, 10, QImage::Format_ARGB32);
        chA.fill(qRgba(40, 80, 120, 255));
        QImage chB = chA;
        for (int y = 2; y < 5; ++y) {
            for (int x = 3; x < 6; ++x) {
                chB.setPixel(x, y, qRgba(210, 80, 120, 255)); // 9 pixels changed ONLY in Red (+170)
            }
        }
        const QString chPathA = directory.filePath(QStringLiteral("ch_red_a.png"));
        const QString chPathB = directory.filePath(QStringLiteral("ch_red_b.png"));
        failures += !require(saveImage(chPathA, chA) && saveImage(chPathB, chB),
                             "per-channel Red fixtures should be saved");

        imagecompare::ImageCompareOptions redOpts;
        redOpts.channelMask = imagecompare::ChannelMask::Red;
        const auto resRed = imagecompare::compareImages(chPathA, chPathB, redOpts);
        failures += !require(resRed.ok && !resRed.equal && resRed.differingPixels == 9
                                 && resRed.maxChannelDifference == 170
                                 && resRed.differenceBounds == QRect(3, 2, 3, 3)
                                 && resRed.differingPercent > 8.9 && resRed.differingPercent < 9.1
                                 && resRed.differenceImage.pixel(3, 2) == qRgba(255, 45, 45, 255),
                             "ChannelMask::Red must report exact differingPixels, percent, bounds, and red diff map");

        for (const auto mask : {imagecompare::ChannelMask::Green,
                                imagecompare::ChannelMask::Blue,
                                imagecompare::ChannelMask::Alpha}) {
            imagecompare::ImageCompareOptions otherOpts;
            otherOpts.channelMask = mask;
            const auto resOther = imagecompare::compareImages(chPathA, chPathB, otherOpts);
            const auto sampleOther = imagecompare::samplePixel(chA, chB, 3, 2, otherOpts);
            failures += !require(resOther.ok && resOther.equal && resOther.differingPixels == 0
                                     && resOther.maxChannelDifference == 0
                                     && resOther.differenceRegions.isEmpty()
                                     && resOther.differenceBounds.isNull()
                                     && !sampleOther.different && sampleOther.maxDiff == 0,
                                 "G/B/A channels must report equal==true and differingPixels==0 on Red-only changes");
        }

        // 2. Green-only, Blue-only, and Alpha-only isolation checks (including Alpha when includeAlpha==false)
        QImage chG = chA; chG.setPixel(1, 1, qRgba(40, 200, 120, 255));
        QImage chBl = chA; chBl.setPixel(2, 2, qRgba(40, 80, 240, 255));
        QImage chAl = chA; chAl.setPixel(4, 4, qRgba(40, 80, 120, 100));
        const QString pG = directory.filePath(QStringLiteral("ch_g.png"));
        const QString pBl = directory.filePath(QStringLiteral("ch_b.png"));
        const QString pAl = directory.filePath(QStringLiteral("ch_a.png"));
        failures += !require(saveImage(pG, chG) && saveImage(pBl, chBl) && saveImage(pAl, chAl),
                             "G/B/A single-channel fixtures should be saved");

        imagecompare::ImageCompareOptions gOpts; gOpts.channelMask = imagecompare::ChannelMask::Green;
        imagecompare::ImageCompareOptions bOpts; bOpts.channelMask = imagecompare::ChannelMask::Blue;
        imagecompare::ImageCompareOptions aOpts; aOpts.channelMask = imagecompare::ChannelMask::Alpha;
        aOpts.includeAlpha = false; // explicit Alpha channel mask must still compare Alpha
        const auto resGOnG = imagecompare::compareImages(chPathA, pG, gOpts);
        const auto resROnG = imagecompare::compareImages(chPathA, pG, redOpts);
        const auto resBOnB = imagecompare::compareImages(chPathA, pBl, bOpts);
        const auto resGOnB = imagecompare::compareImages(chPathA, pBl, gOpts);
        const auto resAOnA = imagecompare::compareImages(chPathA, pAl, aOpts);
        const auto resROnA = imagecompare::compareImages(chPathA, pAl, redOpts);
        failures += !require(resGOnG.ok && !resGOnG.equal && resGOnG.differingPixels == 1 && resGOnG.maxChannelDifference == 120
                                 && resROnG.ok && resROnG.equal && resROnG.differingPixels == 0,
                             "Green-only diff must trigger only in Green mask and be equal in Red mask");
        failures += !require(resBOnB.ok && !resBOnB.equal && resBOnB.differingPixels == 1 && resBOnB.maxChannelDifference == 120
                                 && resGOnB.ok && resGOnB.equal && resGOnB.differingPixels == 0,
                             "Blue-only diff must trigger only in Blue mask and be equal in Green mask");
        failures += !require(resAOnA.ok && !resAOnA.equal && resAOnA.differingPixels == 1 && resAOnA.maxChannelDifference == 155
                                 && resROnA.ok && resROnA.equal && resROnA.differingPixels == 0,
                             "Alpha-only diff must trigger in Alpha mask even when includeAlpha==false, and be equal in Red mask");

        // 3. Perceptual tolerance (CIE Lab ΔE76 JND): suppresses imperceptible shadow/compression jitter while catching real edits
        QImage percA(16, 16, QImage::Format_ARGB32);
        percA.fill(qRgba(12, 12, 18, 255));
        QImage percJitter = percA;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                percJitter.setPixel(x, y, qRgba(12, 12, 21, 255)); // ΔB = 3 in dark blue -> ΔE76 ≈ 1.1 (< 2.3 JND)
            }
        }
        QImage percReal = percJitter;
        percReal.setPixel(8, 8, qRgba(12, 120, 18, 255)); // clearly visible green pixel
        const QString pPercA = directory.filePath(QStringLiteral("perc_a.png"));
        const QString pPercJit = directory.filePath(QStringLiteral("perc_jit.png"));
        const QString pPercReal = directory.filePath(QStringLiteral("perc_real.png"));
        failures += !require(saveImage(pPercA, percA) && saveImage(pPercJit, percJitter) && saveImage(pPercReal, percReal),
                             "perceptual tolerance fixtures should be saved");

        const auto strictJit = imagecompare::compareImages(pPercA, pPercJit);
        imagecompare::ImageCompareOptions percOpts;
        percOpts.perceptualTolerance = true;
        const auto percJit = imagecompare::compareImages(pPercA, pPercJit, percOpts);
        const auto percWithEdit = imagecompare::compareImages(pPercA, pPercReal, percOpts);
        failures += !require(strictJit.ok && !strictJit.equal && strictJit.differingPixels == 256,
                             "default strict mode must detect ±3 dark-blue pixel deltas across all pixels");
        failures += !require(percJit.ok && percJit.equal && percJit.differingPixels == 0,
                             "perceptual tolerance must suppress imperceptible ΔE < 2.3 shadow jitter");
        failures += !require(percWithEdit.ok && !percWithEdit.equal && percWithEdit.differingPixels == 1
                                 && percWithEdit.differenceBounds == QRect(8, 8, 1, 1),
                             "perceptual tolerance must preserve real visible edits while filtering imperceptible jitter");

        // 4. 1px anti-aliased edge denoising: suppresses gray AA fringe on sharp black/white edge, keeps colored dot on same edge
        QImage edgeA(16, 16, QImage::Format_ARGB32);
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                edgeA.setPixel(x, y, x < 8 ? qRgba(0, 0, 0, 255) : qRgba(255, 255, 255, 255));
            }
        }
        QImage edgeAA = edgeA;
        for (int y = 2; y < 14; ++y) {
            edgeAA.setPixel(8, y, qRgba(128, 128, 128, 255)); // 1px neutral gray AA transition along edge
        }
        QImage edgeRedDot = edgeAA;
        edgeRedDot.setPixel(8, 8, qRgba(255, 0, 0, 255)); // real colored edit right on the edge!
        const QString pEdgeA = directory.filePath(QStringLiteral("edge_a.png"));
        const QString pEdgeAA = directory.filePath(QStringLiteral("edge_aa.png"));
        const QString pEdgeDot = directory.filePath(QStringLiteral("edge_dot.png"));
        failures += !require(saveImage(pEdgeA, edgeA) && saveImage(pEdgeAA, edgeAA) && saveImage(pEdgeDot, edgeRedDot),
                             "anti-aliased edge fixtures should be saved");
        const auto strictEdge = imagecompare::compareImages(pEdgeA, pEdgeAA);
        const auto percEdge = imagecompare::compareImages(pEdgeA, pEdgeAA, percOpts);
        const auto percDot = imagecompare::compareImages(pEdgeA, pEdgeDot, percOpts);
        failures += !require(strictEdge.ok && strictEdge.differingPixels == 12
                                 && percEdge.ok && percEdge.equal && percEdge.differingPixels == 0
                                 && percDot.ok && !percDot.equal && percDot.differingPixels == 1
                                 && percDot.differenceBounds == QRect(8, 8, 1, 1),
                             "perceptual mode must denoise 1px gray AA edge fringes without hiding colored edits on the edge");
    }

    // v9.0.0 Bug 7b regression: WIC ImageStripReader EXIF Orientation support (matches QImageReader autoTransform pixel-for-pixel)
#ifdef Q_OS_WIN
    {
        // Build a minimal uncompressed 4x2 RGB baseline TIFF with explicit Orientation tag (274)
        const auto writeOrientedTiff = [](const QString& path, quint16 orientation) -> bool {
            // 4x2 pixels with distinct colors so every rotation/flip produces unique pixel layout
            const uchar pixels[4 * 2 * 3] = {
                255, 0, 0,    0, 255, 0,    0, 0, 255,    255, 255, 0,
                255, 0, 255,  0, 255, 255,  128, 64, 32,  10, 20, 30
            };
            QByteArray tiff;
            auto u16 = [&](quint16 v) { tiff.append(char(v & 0xFF)); tiff.append(char((v >> 8) & 0xFF)); };
            auto u32 = [&](quint32 v) { u16(quint16(v & 0xFFFF)); u16(quint16(v >> 16)); };
            tiff.append("II", 2);
            u16(42);
            u32(8); // IFD at offset 8
            const quint16 numEntries = 10;
            const quint32 bpsOffset = 8 + 2 + numEntries * 12 + 4; // 134
            const quint32 stripOffset = bpsOffset + 6;             // 140
            u16(numEntries);
            auto tag = [&](quint16 id, quint16 type, quint32 count, quint32 val) {
                u16(id); u16(type); u32(count); u32(val);
            };
            tag(256, 4, 1, 4);              // ImageWidth = 4
            tag(257, 4, 1, 2);              // ImageLength = 2
            tag(258, 3, 3, bpsOffset);      // BitsPerSample = 8,8,8
            tag(259, 3, 1, 1);              // Compression = None
            tag(262, 3, 1, 2);              // Photometric = RGB
            tag(273, 4, 1, stripOffset);    // StripOffsets
            tag(274, 3, 1, orientation);    // Orientation
            tag(277, 3, 1, 3);              // SamplesPerPixel = 3
            tag(278, 4, 1, 2);              // RowsPerStrip = 2
            tag(279, 4, 1, sizeof(pixels)); // StripByteCounts
            u32(0); // next IFD
            u16(8); u16(8); u16(8);
            tiff.append(reinterpret_cast<const char*>(pixels), sizeof(pixels));
            QFile f(path);
            return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(tiff) == tiff.size();
        };
        for (const quint16 orient : {quint16(2), quint16(3), quint16(4), quint16(5), quint16(6), quint16(7), quint16(8)}) {
            const QString tiffPath = directory.filePath(QStringLiteral("orient_%1.tif").arg(orient));
            failures += !require(writeOrientedTiff(tiffPath, orient), "write oriented TIFF fixture");
            QImageReader qtReader(tiffPath);
            qtReader.setAutoTransform(true);
            const QImage qtImg = qtReader.read().convertToFormat(QImage::Format_ARGB32);
            imagecompare::ImageStripReader wicReader;
            QString wicErr;
            QImage wicStrip;
            const bool opened = wicReader.open(tiffPath, 0, &wicErr);
            const bool readOk = opened && wicReader.readStrip(0, wicReader.height(), &wicStrip, &wicErr);
            bool pixelsMatch = readOk && !qtImg.isNull()
                && wicStrip.width() == qtImg.width() && wicStrip.height() == qtImg.height();
            if (pixelsMatch) {
                for (int y = 0; y < qtImg.height() && pixelsMatch; ++y) {
                    for (int x = 0; x < qtImg.width(); ++x) {
                        if (wicStrip.pixel(x, y) != qtImg.pixel(x, y)) {
                            pixelsMatch = false;
                            break;
                        }
                    }
                }
            }
            failures += !require(pixelsMatch,
                                 "WIC ImageStripReader must match QImageReader autoTransform for all EXIF orientations 2..8");
        }
    }
#endif

    // v9.3.0 Batch 2: Core ROI, ignore masks, and mismatched-dimension adaptive scaling
    {
        QImage baseA(32, 32, QImage::Format_ARGB32);
        baseA.fill(qRgba(25, 50, 75, 255));
        QImage modB = baseA;
        for (int y = 20; y < 28; ++y) {
            for (int x = 20; x < 28; ++x) {
                modB.setPixel(x, y, qRgba(220, 40, 40, 255));
            }
        }
        const QString pA = directory.filePath(QStringLiteral("roi_core_a.png"));
        const QString pB = directory.filePath(QStringLiteral("roi_core_b.png"));
        failures += !require(saveImage(pA, baseA) && saveImage(pB, modB),
                             "save core ROI/mask fixtures");

        imagecompare::ImageCompareOptions roiOpts;
        roiOpts.roiRect = QRect(0, 0, 16, 16);
        const auto roiRes = imagecompare::compareImages(pA, pB, roiOpts);
        failures += !require(roiRes.ok && roiRes.equal && roiRes.differingPixels == 0
                                 && roiRes.ignoredPixels == 32 * 32 - 16 * 16,
                             "roiRect must ignore all pixels outside ROI");

        imagecompare::ImageCompareOptions maskOpts;
        maskOpts.ignoreMasks = {QRect(20, 20, 8, 8)};
        const auto maskRes = imagecompare::compareImages(pA, pB, maskOpts);
        failures += !require(maskRes.ok && maskRes.equal && maskRes.differingPixels == 0
                                 && maskRes.ignoredPixels == 64,
                             "ignoreMasks must exclude differing pixels inside masked rectangles");

        QImage scaledB(64, 64, QImage::Format_ARGB32);
        scaledB.fill(qRgba(25, 50, 75, 255));
        const QString pScaled = directory.filePath(QStringLiteral("scaled_core_b.png"));
        failures += !require(saveImage(pScaled, scaledB), "save scaled mismatch fixture");
        imagecompare::ImageCompareOptions scaleOpts;
        scaleOpts.scaleToFitMismatch = true;
        const auto scaleRes = imagecompare::compareImages(pA, pScaled, scaleOpts);
        failures += !require(scaleRes.ok && scaleRes.equal && scaleRes.differingPixels == 0
                                 && scaleRes.scaledRightToMatchLeft
                                 && scaleRes.originalWidthB == 64 && scaleRes.originalHeightB == 64,
                             "scaleToFitMismatch must scale right image to match left dimensions");
    }

    if (failures == 0) {
        std::cout << "All image comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
