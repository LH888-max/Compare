#ifndef BFC_DOCUMENT_EXTRACTOR_H
#define BFC_DOCUMENT_EXTRACTOR_H

#include <QString>

namespace textcompare {
namespace docext {

bool extractDocxText(const QString& path, QString* textOut, QString* error);
bool extractPptxText(const QString& path, QString* textOut, QString* error);
bool extractOdtText(const QString& path, QString* textOut, QString* error);
bool extractRtfText(const QString& path, QString* textOut, QString* error);
bool extractPdfText(const QString& path, QString* textOut, QString* error);

} // namespace docext
} // namespace textcompare

#endif // BFC_DOCUMENT_EXTRACTOR_H
