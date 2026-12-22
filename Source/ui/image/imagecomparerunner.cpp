#include "imagecomparerunner.h"
#include "asynctaskhost.h"
#include "imagealign.h"
#include "printbus.h"

#include <QColorSpace>
#include <QImageReader>
#include <QPointer>
#include <QWidget>
#include <memory>

namespace {
QString text(const char* value)
{
    return QString::fromUtf8(value);
}
} // namespace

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
    if (pageCount > 1 && pageIndex > 0 && pageIndex < pageCount && reader.jumpToImage(pageIndex)) {
        QImage img = reader.read();
        if (!img.isNull() && colorSpaceFallback) {
            const QColorSpace cs = img.colorSpace();
            if (cs.isValid()) *colorSpaceFallback = cs.description();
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
    if (!img.isNull()
        && (img.format() == QImage::Format_Indexed8
            || img.format() == QImage::Format_Mono
            || img.format() == QImage::Format_MonoLSB)) {
        img = img.convertToFormat(QImage::Format_ARGB32);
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
            payload->result = imagecompare::compareImages(
                leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const imagecompare::ImageProgress& progress) {
                    report(progress.rowsProcessed, progress.rowsTotal, QString());
                });
            if (payload->result.ok && !payload->result.canceled
                && !canceled.load(std::memory_order_acquire)) {
                const int pageIdx = payload->result.comparedPageIndex;
                const QImage rawLeft = (pageIdx < payload->result.pageCountA)
                    ? loadBoundedPreviewImage(leftPath, &payload->leftCsFallback, pageIdx)
                    : QImage();
                const QImage rawRight = (pageIdx < payload->result.pageCountB)
                    ? loadBoundedPreviewImage(rightPath, &payload->rightCsFallback, pageIdx)
                    : QImage();
                payload->leftMeta = imagecompare::readImageMetadata(leftPath, rawLeft);
                payload->rightMeta = imagecompare::readImageMetadata(rightPath, rawRight);
                payload->leftPreview = imagecompare::applySideTransform(
                    rawLeft, options.leftRotationDeg, options.leftFlipH, options.leftFlipV);
                payload->rightPreview = imagecompare::applySideTransform(
                    rawRight, options.rightRotationDeg, options.rightFlipH, options.rightFlipV);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? text("无法完成图片比较。") : payload->result.error;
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
            out.error = alignBox->error.isEmpty() ? text("无法完成自动像素对齐。") : alignBox->error;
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
    job.title = text("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = leftImg;
    job.rightImage = rightImg;
    job.diffImage = diffImg;
    job.imageSummary = text("左侧：%1\n右侧：%2\n%3").arg(leftPath, rightPath, summary);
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
    job.title = text("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = leftImg;
    job.rightImage = rightImg;
    job.diffImage = diffImg;
    job.imageSummary = text("左侧：%1\n右侧：%2\n%3").arg(leftPath, rightPath, summary);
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
    job.title = text("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = leftImg;
    job.rightImage = rightImg;
    job.diffImage = diffImg;
    job.imageSummary = text("左侧：%1\n右侧：%2\n%3").arg(leftPath, rightPath, summary);
    return printbus::promptExportPdf(parent, job, savedPathOut);
}
