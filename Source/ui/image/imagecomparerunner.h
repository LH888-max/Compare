#ifndef BFC_IMAGECOMPARERUNNER_H
#define BFC_IMAGECOMPARERUNNER_H

#include "imagecomparer.h"
#include "imagemetadata.h"

#include <QImage>
#include <QObject>
#include <QString>
#include <functional>

namespace comparetask {
class AsyncTaskHost;
}
class QWidget;

class ImageCompareRunner : public QObject {
    Q_OBJECT

public:
    struct ComparePayload {
        imagecompare::ImageCompareResult result;
        QImage leftPreview;
        QImage rightPreview;
        imagecompare::ImageMetadata leftMeta;
        imagecompare::ImageMetadata rightMeta;
        QString leftCsFallback;
        QString rightCsFallback;
    };

    explicit ImageCompareRunner(QObject* parent = nullptr);
    ~ImageCompareRunner() override;

    bool isBusy() const;
    void cancel();
    void cancelAndWait();

    void startCompare(const QString& leftPath,
                      const QString& rightPath,
                      const imagecompare::ImageCompareOptions& options,
                      const std::function<void(int rowsTotal, int rowsProcessed)>& onProgress,
                      const std::function<void(bool canceled, bool ok, const QString& error,
                                               const ComparePayload& payload)>& onFinished);

    void startAutoAlign(const QString& leftPath,
                        const QString& rightPath,
                        const imagecompare::ImageCompareOptions& options,
                        const std::function<void(bool canceled, bool ok, const QString& error,
                                                 int offsetX, int offsetY, double confidence)>& onFinished);

    bool startSingleSidePreview(const QString& path,
                                const std::function<void(bool canceled, bool ok, const QImage& image,
                                                         const imagecompare::ImageMetadata& meta,
                                                         const QString& colorSpaceFallback)>& onFinished);

    static QImage loadBoundedPreviewImage(const QString& path,
                                          QString* colorSpaceFallback = nullptr,
                                          int pageIndex = 0);

    static bool exportPdfReport(const QString& path,
                                const QString& leftPath,
                                const QString& rightPath,
                                const QString& summary,
                                const QImage& leftImg,
                                const QImage& rightImg,
                                const QImage& diffImg,
                                QString* error = nullptr);
    static void printPreview(QWidget* parent,
                             const QString& leftPath,
                             const QString& rightPath,
                             const QString& summary,
                             const QImage& leftImg,
                             const QImage& rightImg,
                             const QImage& diffImg);
    static bool promptExportPdf(QWidget* parent,
                                const QString& leftPath,
                                const QString& rightPath,
                                const QString& summary,
                                const QImage& leftImg,
                                const QImage& rightImg,
                                const QImage& diffImg,
                                QString* savedPathOut = nullptr);

private:
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
};

#endif // BFC_IMAGECOMPARERUNNER_H
