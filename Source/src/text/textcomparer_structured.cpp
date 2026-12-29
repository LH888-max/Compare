#include "textcomparer_internal.h"
#include "document_extractor.h"
#include "externalconverter.h"
#include "structuredsemantic.h"
#include "i18n.h"

#include <QFileInfo>

namespace textcompare {


QString structuredFormatKey(StructuredFormat format)
{
    switch (format) {
    case StructuredFormat::None: return QStringLiteral("none");
    case StructuredFormat::Auto: return QStringLiteral("auto");
    case StructuredFormat::Json: return QStringLiteral("json");
    case StructuredFormat::Yaml: return QStringLiteral("yaml");
    case StructuredFormat::Toml: return QStringLiteral("toml");
    case StructuredFormat::Xml:  return QStringLiteral("xml");
    case StructuredFormat::Ini:  return QStringLiteral("ini");
    }
    return QStringLiteral("none");
}

StructuredFormat parseStructuredFormat(const QString& key, bool* ok)
{
    const QString lowered = key.trimmed().toLower();
    if (ok) *ok = true;
    if (lowered.isEmpty() || lowered == QLatin1String("none") || lowered == QLatin1String("off")) {
        return StructuredFormat::None;
    }
    if (lowered == QLatin1String("auto")) return StructuredFormat::Auto;
    if (lowered == QLatin1String("json")) return StructuredFormat::Json;
    if (lowered == QLatin1String("yaml") || lowered == QLatin1String("yml")) return StructuredFormat::Yaml;
    if (lowered == QLatin1String("toml")) return StructuredFormat::Toml;
    if (lowered == QLatin1String("xml"))  return StructuredFormat::Xml;
    if (lowered == QLatin1String("ini"))  return StructuredFormat::Ini;
    if (ok) *ok = false;
    return StructuredFormat::None;
}

QString structuredFormatLabel(StructuredFormat format)
{
    switch (format) {
    case StructuredFormat::None: return i18n::tr("关闭");
    case StructuredFormat::Auto: return i18n::tr("自动 (JSON/YAML/TOML/XML/INI)");
    case StructuredFormat::Json: return i18n::tr("JSON 规范化");
    case StructuredFormat::Yaml: return i18n::tr("YAML 规范化");
    case StructuredFormat::Toml: return i18n::tr("TOML 规范化");
    case StructuredFormat::Xml:  return i18n::tr("XML 规范化");
    case StructuredFormat::Ini:  return i18n::tr("INI 规范化");
    }
    return i18n::tr("关闭");
}

StructuredFormat detectStructuredFormat(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("json") || ext == QLatin1String("jsonc")) {
        return StructuredFormat::Json;
    }
    if (ext == QLatin1String("yaml") || ext == QLatin1String("yml")) {
        return StructuredFormat::Yaml;
    }
    if (ext == QLatin1String("toml")) {
        return StructuredFormat::Toml;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("xhtml")
        || ext == QLatin1String("svg") || ext == QLatin1String("xaml")
        || ext == QLatin1String("csproj") || ext == QLatin1String("vcxproj")
        || ext == QLatin1String("plist") || ext == QLatin1String("config")) {
        return StructuredFormat::Xml;
    }
    if (ext == QLatin1String("ini") || ext == QLatin1String("cfg")
        || ext == QLatin1String("conf") || ext == QLatin1String("inf")
        || ext == QLatin1String("desktop")) {
        return StructuredFormat::Ini;
    }
    return StructuredFormat::None;
}

bool preprocessStructuredText(const QString& input,
                              StructuredFormat format,
                              QString* formattedOut,
                              QString* warningOut)
{
    return semantic::canonicalizeText(input, format, formattedOut, warningOut);
}

bool isDocumentTextPath(const QString& path)
{
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".docx")) || lower.endsWith(QLatin1String(".pdf"))
        || lower.endsWith(QLatin1String(".pptx")) || lower.endsWith(QLatin1String(".odt"))
        || lower.endsWith(QLatin1String(".rtf"))) {
        return true;
    }
    return externalconverter::hasConverterForPath(path);
}

bool extractDocumentText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = i18n::tr("文档纯文本输出目标为空。");
        return false;
    }
    textOut->clear();
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = i18n::tr("文档文件不存在：") + path;
        return false;
    }
    if (externalconverter::hasConverterForPath(path)) {
        return externalconverter::convertToText(path, textOut, error);
    }
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".docx"))) {
        return docext::extractDocxText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".pptx"))) {
        return docext::extractPptxText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".odt"))) {
        return docext::extractOdtText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".rtf"))) {
        return docext::extractRtfText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".pdf"))) {
        return docext::extractPdfText(path, textOut, error);
    }
    if (error) *error = i18n::tr("不支持的文档提取格式：") + path;
    return false;
}

} // namespace textcompare
