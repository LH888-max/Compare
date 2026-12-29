#include "filecontentpipeline.h"

#include "externalconverter.h"
#include "textcodec.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>

namespace contentpipeline {

namespace {


QString builtInDocTag(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("docx")) return QStringLiteral("DOCX");
    if (ext == QLatin1String("pptx")) return QStringLiteral("PPTX");
    if (ext == QLatin1String("odt")) return QStringLiteral("ODT");
    if (ext == QLatin1String("rtf")) return QStringLiteral("RTF");
    if (ext == QLatin1String("pdf")) return QStringLiteral("PDF");
    return QString();
}

void truncateToLines(QString* value, int maxLines, bool* truncatedOut)
{
    if (!value || maxLines <= 0) return;
    int lines = 0;
    const int n = value->size();
    for (int i = 0; i < n; ++i) {
        if (value->at(i) == QLatin1Char('\n')) {
            ++lines;
            if (lines >= maxLines) {
                value->truncate(i + 1);
                if (truncatedOut) *truncatedOut = true;
                return;
            }
        }
    }
}

bool decodeBoundedFile(const QString& path,
                       const QString& encodingOverride,
                       qint64 maxBytes,
                       QString* outText,
                       bool* truncatedOut,
                       QString* errorOut)
{
    if (!outText) return false;
    outText->clear();
    if (truncatedOut) *truncatedOut = false;

    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() < 0) {
        if (errorOut) *errorOut = i18n::tr("文件不存在或不可读取：") + path;
        return false;
    }

    const qint64 limit = maxBytes > 0 ? maxBytes : (16ll * 1024ll * 1024ll);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = i18n::tr("无法读取文件：") + path;
        return false;
    }

    const QByteArray raw = file.read(limit);
    if (fi.size() > limit && truncatedOut) {
        *truncatedOut = true;
    }

    textcodec::Encoding forced = textcodec::Encoding::Utf8;
    if (!encodingOverride.trimmed().isEmpty()
        && textcodec::parseEncodingName(encodingOverride, &forced)) {
        return textcodec::decodeBytesWithEncoding(raw, forced, outText, nullptr, errorOut);
    }
    if (textcodec::decodeBytes(raw, outText, nullptr, nullptr, nullptr)) {
        return true;
    }
    *outText = textcodec::decodePreview(raw, false);
    return true;
}

} // namespace

bool isBuiltInDocumentPath(const QString& path)
{
    const QString lower = path.toLower();
    return lower.endsWith(QLatin1String(".docx"))
        || lower.endsWith(QLatin1String(".pptx"))
        || lower.endsWith(QLatin1String(".odt"))
        || lower.endsWith(QLatin1String(".rtf"))
        || lower.endsWith(QLatin1String(".pdf"));
}

bool looksBinarySample(const QByteArray& sample)
{
    if (sample.isEmpty()) return false;
    if (sample.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(sample.at(0));
        const unsigned char b1 = static_cast<unsigned char>(sample.at(1));
        if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
            return false;
        }
    }
    return sample.contains('\0');
}

bool looksBinaryFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    return looksBinarySample(file.read(8192));
}

ContentKind classifyPath(const QString& path, bool probeBinary)
{
    if (externalconverter::hasConverterForPath(path)) {
        return ContentKind::ExternalConverted;
    }
    if (isBuiltInDocumentPath(path)) {
        return ContentKind::DocumentExtract;
    }
    if (textcompare::detectStructuredFormat(path) != textcompare::StructuredFormat::None) {
        if (!probeBinary || !looksBinaryFile(path)) {
            return ContentKind::StructuredData;
        }
        return ContentKind::Binary;
    }
    if (textlexer::detectLanguage(path) != textlexer::Language::Plain) {
        if (!probeBinary || !looksBinaryFile(path)) {
            return ContentKind::SourceCode;
        }
        return ContentKind::Binary;
    }
    if (probeBinary && looksBinaryFile(path)) {
        return ContentKind::Binary;
    }
    return ContentKind::PlainText;
}

bool canCompareAsRulesText(ContentKind leftKind, ContentKind rightKind)
{
    if (leftKind == ContentKind::DocumentExtract || leftKind == ContentKind::ExternalConverted
        || rightKind == ContentKind::DocumentExtract || rightKind == ContentKind::ExternalConverted) {
        return true;
    }
    return leftKind != ContentKind::Binary && rightKind != ContentKind::Binary;
}

QString contentKindLabel(ContentKind kind, const QString& path)
{
    switch (kind) {
    case ContentKind::ExternalConverted:
        return i18n::tr("外部转换");
    case ContentKind::DocumentExtract: {
        const QString tag = builtInDocTag(path);
        return tag.isEmpty() ? i18n::tr("文档抽取") : (tag + i18n::tr(" 文档"));
    }
    case ContentKind::StructuredData: {
        const auto fmt = textcompare::detectStructuredFormat(path);
        if (fmt != textcompare::StructuredFormat::None) {
            return textcompare::structuredFormatKey(fmt).toUpper() + i18n::tr(" 结构化");
        }
        return i18n::tr("结构化文本");
    }
    case ContentKind::SourceCode:
        return i18n::tr("源码");
    case ContentKind::Binary:
        return i18n::tr("二进制");
    case ContentKind::PlainText:
    default:
        return i18n::tr("纯文本");
    }
}

ExtractedContent extractFileContent(const QString& path,
                                    const ExtractOptions& options,
                                    const std::function<bool()>& shouldCancel)
{
    ExtractedContent out;
    if (shouldCancel && shouldCancel()) {
        out.canceled = true;
        return out;
    }

    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() < 0) {
        out.error = i18n::tr("文件不存在或无法访问：") + path;
        return out;
    }

    out.language = textlexer::detectLanguage(path);

    if (options.allowExternalConverter && externalconverter::hasConverterForPath(path)) {
        out.kind = ContentKind::ExternalConverted;
        out.formatBadge = contentKindLabel(out.kind, path);
        QString convErr;
        if (!externalconverter::convertToText(path, &out.text, &convErr, shouldCancel)) {
            if (shouldCancel && shouldCancel()) {
                out.canceled = true;
            } else {
                out.error = convErr.isEmpty() ? i18n::tr("外部转换器执行失败。") : convErr;
            }
            return out;
        }
        truncateToLines(&out.text, options.maxPreviewLines, &out.truncated);
        out.ok = true;
        return out;
    }

    if (options.allowDocumentExtract && isBuiltInDocumentPath(path)) {
        out.kind = ContentKind::DocumentExtract;
        out.formatBadge = contentKindLabel(out.kind, path);
        if (fi.size() == 0) {
            out.ok = true;
            return out;
        }
        QString docErr;
        if (!textcompare::extractDocumentText(path, &out.text, &docErr)) {
            out.error = docErr.isEmpty() ? i18n::tr("文档文本抽取失败。") : docErr;
            return out;
        }
        if (shouldCancel && shouldCancel()) {
            out.canceled = true;
            return out;
        }
        truncateToLines(&out.text, options.maxPreviewLines, &out.truncated);
        out.ok = true;
        return out;
    }

    if (looksBinaryFile(path)) {
        out.kind = ContentKind::Binary;
        out.formatBadge = contentKindLabel(out.kind, path);
        out.ok = true;
        return out;
    }

    const auto detectedFmt = textcompare::detectStructuredFormat(path);
    out.kind = (detectedFmt != textcompare::StructuredFormat::None)
        ? ContentKind::StructuredData
        : (out.language != textlexer::Language::Plain
               ? ContentKind::SourceCode
               : ContentKind::PlainText);
    out.structuredFormat = detectedFmt;
    out.formatBadge = contentKindLabel(out.kind, path);

    const bool wantStructured = options.allowStructuredNormalize
        && options.structuredFormat != textcompare::StructuredFormat::None;
    const auto effectiveFmt = (options.structuredFormat == textcompare::StructuredFormat::Auto)
        ? detectedFmt
        : options.structuredFormat;

    if (!decodeBoundedFile(path, options.encodingOverride, options.maxBytes,
                           &out.text, &out.truncated, &out.error)) {
        return out;
    }

    if (shouldCancel && shouldCancel()) {
        out.canceled = true;
        return out;
    }

    constexpr qint64 kMaxStructuredBytes = 16ll * 1024ll * 1024ll;
    if (wantStructured && effectiveFmt != textcompare::StructuredFormat::None
        && !out.truncated && fi.size() <= kMaxStructuredBytes) {
        QString normalized;
        QString warn;
        if (textcompare::preprocessStructuredText(out.text, effectiveFmt, &normalized, &warn)) {
            out.text = std::move(normalized);
        } else if (!warn.isEmpty()) {
            out.notice = warn;
        }
    } else if (wantStructured && effectiveFmt != textcompare::StructuredFormat::None
               && fi.size() > kMaxStructuredBytes) {
        out.notice = i18n::tr("文件超过 16 MiB，已回退为原始文本");
    }

    truncateToLines(&out.text, options.maxPreviewLines, &out.truncated);
    out.ok = true;
    return out;
}

} // namespace contentpipeline
