#ifndef PRINTBUS_H
#define PRINTBUS_H

#include <QImage>
#include <QString>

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

void configurePrinter(QPrinter* printer, bool landscape = true);
void paintJob(const PrintJob& job, QPrinter* printer);
bool exportPdf(const PrintJob& job, const QString& pdfPath, QString* error = nullptr);
void preview(QWidget* parent, const PrintJob& job);
bool promptExportPdf(QWidget* parent, const PrintJob& job, QString* savedPath = nullptr);

} // namespace printbus

#endif // PRINTBUS_H
