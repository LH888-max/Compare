#ifndef PRINTBUS_H
#define PRINTBUS_H

#include <QImage>
#include <QPageLayout>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

class QPrinter;
class QWidget;

namespace printbus {

struct PrintJob {
    QString title;
    QString html;
    QString suggestedPdfName;
    bool landscape = true;
    QImage leftImage;
    QImage rightImage;
    QImage diffImage;
    QString imageSummary;
};

struct PrintJobConfig {
    QPageLayout pageLayout;
    bool hasCustomLayout = false;
    bool grayScale = false;
    int fromPage = 0; // 0 = all pages
    int toPage = 0;
};

std::unique_ptr<QPrinter> createPreviewPrinter(bool highResolution = false);
void configurePrinter(QPrinter* printer, bool landscape = true);
void paintJob(const PrintJob& job, QPrinter* printer);
bool exportPdf(const PrintJob& job,
               const QString& pdfPath,
               QString* error = nullptr,
               const PrintJobConfig* config = nullptr);
void preview(QWidget* parent, const PrintJob& job);
bool promptExportPdf(QWidget* parent,
                     const PrintJob& job,
                     QString* savedPath = nullptr,
                     const PrintJobConfig* config = nullptr);
QString buildTableHtml(const QString& title,
                       const QVector<QPair<QString, QString>>& summary,
                       const QStringList& headers,
                       const QVector<QStringList>& rows);

} // namespace printbus

#endif // PRINTBUS_H
