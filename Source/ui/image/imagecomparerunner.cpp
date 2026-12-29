#include "imagecomparerunner.h"
#include "asynctaskhost.h"
#include "imagealign.h"
#include "printbus.h"
#include "i18n.h"

#include <QColorSpace>
#include <QImageReader>
#include <QPointer>
#include <QWidget>
#include <memory>


ImageCompareRunner::ImageCompareRunner(QObject* parent)
    : QObject(parent),
      taskHost_(new comparetask::AsyncTaskHost(this))
{
}

ImageCompareRunner::~ImageCompareRunner()
{
    cancelAndWait();
}

void ImageCompareRunner::cancelAndWait()
{
    if (taskHost_) taskHost_->cancelAndWait();
}

bool ImageCompareRunner::isBusy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void ImageCompareRunner::cancel()
{
    if (taskHost_) taskHost_->requestCancel();
}

QImage ImageCompareRunner::loadBoundedPreviewImage(const QString& path,
                                                   QString* colorSpaceFallback,
                                                   int pageIndex)
{
    QImageReader sizeProbe(path);
    sizeProbe.setAutoTransform(true);
    const QSize rawSz = sizeProbe.size();
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const int pageCount = qMax(1, reader.imageCount());
    constexpr quint64 kMaxPreviewPixels = 16ull * 1024ull * 1024ull;
    if (rawSz.isValid()
        && static_cast<quint64>(rawSz.width()) * static_cast<quint64>(rawSz.height()) > kMaxPreviewPixels) {
        QSize scaled = rawSz;
        scaled.scale(4096, 4096, Qt::KeepAspectRatio);
        reader.setScaledSize(scaled);
    }
    const QByteArray fmt = reader.format().toLower();
    const bool seqAdvance = (fmt == "gif" || fmt == "webp");
    if (pageCount > 1 && pageIndex > 0 && pageIndex < pageCount && !seqAdvance && reader.jumpToImage(pageIndex)) {
        QImage img = reader.read();
        if (!img.isNull() && colorSpaceFallback) {
            const QColorSpace cs = img.colorSpace();
            if (cs.isValid()) *colorSpaceFallback = cs.description();
        }
        if (!img.isNull() && img.format() != QImage::Format_ARGB32_Premultiplied) {
            img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
        return img;
    }
    QImage img = reader.read();
    for (int step = 1; step <= pageIndex && !img.isNull(); ++step) {
        img = reader.read();
    }
    if (!img.isNull() && colorSpaceFallback) {
        const QColorSpace cs = img.colorSpace();
        if (cs.isValid()) *colorSpaceFallback = cs.description();
    }
    if (!img.isNull() && img.format() != QImage::Format_ARGB32_Premultiplied) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return img;
}

void ImageCompareRunner::startCompare(
    const QString& leftPath,
    const QString& rightPath,
    const imagecompare::ImageCompareOptions& options,
    const std::function<void(int rowsTotal, int rowsProcessed)>& onProgress,
    const std::function<void(bool canceled, bool ok, const QString& error,
                             const ComparePayload& payload)>& onFinished)
{
    auto payload = std::make_shared<ComparePayload>();
    const QPointer<ImageCompareRunner> self(this);
    taskHost_->start(
        [leftPath, rightPath, options, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            imagecompare::ImageCompareOptions compareOpts = options;
            compareOpts.capturePreviews = true;
            payload->result = imagecompare::compareImages(
                leftPath, rightPath, compareOpts,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const imagecompare::ImageProgress& progress) {
                    report(progress.rowsProcessed, progress.rowsTotal, QString());
                });
            if (payload->result.ok && !payload->result.canceled
                && !canceled.load(std::memory_order_acquire)) {
                const int pageIdx = payload->result.comparedPageIndex;
                if (!payload->result.previewA.isNull()) {
                    payload->leftPreview = payload->result.previewA;
                    const QColorSpace csA = payload->leftPreview.colorSpace();
                    if (csA.isValid()) payload->leftCsFallback = csA.description();
                } else if (pageIdx < payload->result.pageCountA) {
                    const QImage rawLeft = loadBoundedPreviewImage(leftPath, &payload->leftCsFallback, pageIdx);
                    payload->leftPreview = imagecompare::applySideTransform(
                        rawLeft, options.leftRotationDeg, options.leftFlipH, options.leftFlipV);
                }
                if (!payload->result.previewB.isNull()) {
                    payload->rightPreview = payload->result.previewB;
                    const QColorSpace csB = payload->rightPreview.colorSpace();
                    if (csB.isValid()) payload->rightCsFallback = csB.description();
                } else if (pageIdx < payload->result.pageCountB) {
                    const QImage rawRight = loadBoundedPreviewImage(rightPath, &payload->rightCsFallback, pageIdx);
                    payload->rightPreview = imagecompare::applySideTransform(
                        rawRight, options.rightRotationDeg, options.rightFlipH, options.rightFlipV);
                }
                payload->leftMeta = imagecompare::readImageMetadata(leftPath, payload->leftPreview);
                payload->rightMeta = imagecompare::readImageMetadata(rightPath, payload->rightPreview);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? i18n::tr("无法完成图片比较。") : payload->result.error;
            return out;
        },
        [self, payload, onFinished](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (onFinished) {
                onFinished(out.canceled || payload->result.canceled,
                           out.ok && payload->result.ok,
                           out.error,
                           *payload);
            }
        },
        [self, onProgress](int rowsProcessed, int rowsTotal, const QString&) {
            if (self && onProgress) onProgress(rowsTotal, rowsProcessed);
        });
}

void ImageCompareRunner::startAutoAlign(
    const QString& leftPath,
    const QString& rightPath,
    const imagecompare::ImageCompareOptions& options,
    const std::function<void(bool canceled, bool ok, const QString& error,
                             int offsetX, int offsetY, double confidence)>& onFinished)
{
    auto alignBox = std::make_shared<imagecompare::AutoAlignResult>();
    const QPointer<ImageCompareRunner> self(this);
    taskHost_->start(
        [leftPath, rightPath, options, alignBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *alignBox = imagecompare::autoAlignFiles(
                leftPath, rightPath, options, 256,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = alignBox->ok;
            out.canceled = alignBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = alignBox->error.isEmpty() ? i18n::tr("无法完成自动像素对齐。") : alignBox->error;
            return out;
        },
        [self, alignBox, onFinished](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (onFinished) {
                onFinished(out.canceled || alignBox->canceled,
                           out.ok && alignBox->ok,
                           out.error,
                           alignBox->offsetX,
                           alignBox->offsetY,
                           alignBox->confidence);
            }
        });
}

bool ImageCompareRunner::startSingleSidePreview(
    const QString& path,
    const std::function<void(bool canceled, bool ok, const QImage& image,
                             const imagecompare::ImageMetadata& meta,
                             const QString& colorSpaceFallback)>& onFinished)
{
    struct SinglePreviewPayload {
        QImage image;
        imagecompare::ImageMetadata meta;
        QString csFallback;
    };
    auto box = std::make_shared<SinglePreviewPayload>();
    const QPointer<ImageCompareRunner> self(this);
    return taskHost_->start(
        [path, box](const std::atomic_bool& canceled,
                    const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            if (canceled.load(std::memory_order_acquire)) {
                out.canceled = true;
                return out;
            }
            box->image = loadBoundedPreviewImage(path, &box->csFallback, 0);
            if (canceled.load(std::memory_order_acquire)) {
                out.canceled = true;
                return out;
            }
            if (box->image.isNull()) {
                out.error = i18n::tr("无法解码单侧图像");
                return out;
            }
            box->meta = imagecompare::readImageMetadata(path, box->image);
            out.ok = true;
            return out;
        },
        [self, box, onFinished](const comparetask::AsyncTaskOutcome& out) {
            if (!self || !onFinished) return;
            onFinished(out.canceled, out.ok && !box->image.isNull(),
                       box->image, box->meta, box->csFallback);
        });
}

bool ImageCompareRunner::exportPdfReport(const QString& path,
                                         const QString& leftPath,
                                         const QString& rightPath,
                                         const QString& summary,
                                         const QImage& leftImg,
                                         const QImage& rightImg,
                                         const QImage& diffImg,
                                         QString* error)
{
    printbus::PrintJob job;
    job.title = i18n::tr("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = leftImg;
    job.rightImage = rightImg;
    job.diffImage = diffImg;
    job.imageSummary = i18n::tr("左侧：%1\n右侧：%2\n%3").arg(leftPath, rightPath, summary);
    return printbus::exportPdf(job, path, error);
}

void ImageCompareRunner::printPreview(QWidget* parent,
                                      const QString& leftPath,
                                      const QString& rightPath,
                                      const QString& summary,
                                      const QImage& leftImg,
                                      const QImage& rightImg,
                                      const QImage& diffImg)
{
    printbus::PrintJob job;
    job.title = i18n::tr("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = leftImg;
    job.rightImage = rightImg;
    job.diffImage = diffImg;
    job.imageSummary = i18n::tr("左侧：%1\n右侧：%2\n%3").arg(leftPath, rightPath, summary);
    printbus::preview(parent, job);
}

bool ImageCompareRunner::promptExportPdf(QWidget* parent,
                                         const QString& leftPath,
                                         const QString& rightPath,
                                         const QString& summary,
                                         const QImage& leftImg,
                                         const QImage& rightImg,
                                         const QImage& diffImg,
                                         QString* savedPathOut)
{
    printbus::PrintJob job;
    job.title = i18n::tr("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = leftImg;
    job.rightImage = rightImg;
    job.diffImage = diffImg;
    job.imageSummary = i18n::tr("左侧：%1\n右侧：%2\n%3").arg(leftPath, rightPath, summary);
    return printbus::promptExportPdf(parent, job, savedPathOut);
}
