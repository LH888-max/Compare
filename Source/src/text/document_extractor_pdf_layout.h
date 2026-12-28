#ifndef BFC_DOCUMENT_EXTRACTOR_PDF_LAYOUT_H
#define BFC_DOCUMENT_EXTRACTOR_PDF_LAYOUT_H

#include <QByteArray>
#include <QString>
#include <QVector>

#include <functional>

namespace textcompare {
namespace docext {

struct PdfTextFragment {
    double x = 0.0;
    double y = 0.0;
    double fontSize = 12.0;
    double widthEstimate = 0.0;
    int streamOrder = 0;
    QString text;
};

using PdfFontSelectCallback = std::function<void(const QByteArray& fontName)>;
using PdfDecodeStringCallback = std::function<QString(const QByteArray& rawBytes)>;

bool isWideCjkChar(QChar ch);

void collectPdfPageFragments(const QByteArray& content,
                             const PdfFontSelectCallback& onSelectFont,
                             const PdfDecodeStringCallback& onDecodeString,
                             int maxFragments,
                             QVector<PdfTextFragment>* outFragments);

QString reflowPdfPageFragments(const QVector<PdfTextFragment>& fragments,
                               int maxChars);

} // namespace docext
} // namespace textcompare

#endif // BFC_DOCUMENT_EXTRACTOR_PDF_LAYOUT_H
