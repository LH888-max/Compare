#ifndef BFC_FILECONTENTPIPELINE_H
#define BFC_FILECONTENTPIPELINE_H

#include "textcomparer.h"
#include "textlexer.h"

#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include <functional>

namespace contentpipeline {

enum class ContentKind {
    PlainText,
    SourceCode,
    StructuredData,
    DocumentExtract,
    ExternalConverted,
    Binary
};

struct ExtractOptions {
    bool allowExternalConverter = true;
    bool allowDocumentExtract = true;
    bool allowStructuredNormalize = true;
    textcompare::StructuredFormat structuredFormat = textcompare::StructuredFormat::Auto;
    QString encodingOverride;
    qint64 maxBytes = 16ll * 1024ll * 1024ll;
    int maxPreviewLines = 0; // 0 = unlimited
};

struct ExtractedContent {
    bool ok = false;
    bool canceled = false;
    bool truncated = false;
    ContentKind kind = ContentKind::PlainText;
    textcompare::StructuredFormat structuredFormat = textcompare::StructuredFormat::None;
    textlexer::Language language = textlexer::Language::Plain;
    QString text;
    QString formatBadge;
    QString notice;
    QString error;
};

bool isBuiltInDocumentPath(const QString& path);
bool looksBinarySample(const QByteArray& sample);
bool looksBinaryFile(const QString& path);

ContentKind classifyPath(const QString& path, bool probeBinary = true);
bool canCompareAsRulesText(ContentKind leftKind, ContentKind rightKind);
QString contentKindLabel(ContentKind kind, const QString& path = QString());

ExtractedContent extractFileContent(const QString& path,
                                    const ExtractOptions& options = ExtractOptions(),
                                    const std::function<bool()>& shouldCancel = {});

} // namespace contentpipeline

#endif // BFC_FILECONTENTPIPELINE_H
