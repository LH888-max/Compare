#include "structuredsemantic.h"
#include "i18n.h"

#include <QRegularExpression>

namespace semantic {


QString formatJsonPathChild(const QString& parentPath, const QString& key)
{
    static const QRegularExpression kSimple(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if (kSimple.match(key).hasMatch()) {
        return parentPath + QLatin1Char('.') + key;
    }
    QString esc = key;
    esc.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    esc.replace(QLatin1Char('\''), QStringLiteral("\\'"));
    return QStringLiteral("%1['%2']").arg(parentPath, esc);
}

QString formatJsonPathIndex(const QString& parentPath, int index)
{
    return QStringLiteral("%1[%2]").arg(parentPath).arg(index);
}

bool isSemanticNumberLexeme(const QString& s)
{
    static const QRegularExpression kNumRe(
        QStringLiteral("^[+-]?(?:0[xX][0-9a-fA-F](?:[0-9a-fA-F_]*[0-9a-fA-F])?|"
                       "0[oO][0-7](?:[0-7_]*[0-7])?|"
                       "0[bB][01](?:[01_]*[01])?|"
                       "(?:0|[1-9](?:[0-9_]*[0-9])?)"
                       "(?:\\.[0-9](?:[0-9_]*[0-9])?)?"
                       "(?:[eE][+-]?[0-9](?:[0-9_]*[0-9])?)?)$"));
    return kNumRe.match(s).hasMatch();
}

QString formatNodeSummary(const Node& node)
{
    switch (node.kind) {
    case Node::Null: return QStringLiteral("null");
    case Node::Bool: return node.boolVal ? QStringLiteral("true") : QStringLiteral("false");
    case Node::Number: return node.textVal;
    case Node::String:
        if (node.textVal.size() > 160) {
            return node.textVal.left(157) + QStringLiteral("...");
        }
        return node.textVal;
    case Node::Array: return i18n::tr("[%1 项]").arg(node.children.size());
    case Node::Object: return i18n::tr("{%1 个键}").arg(node.entries.size());
    case Node::XmlElement: return QStringLiteral("<%1>").arg(node.key);
    case Node::XmlText:
    case Node::XmlCData:
    case Node::XmlComment:
    case Node::XmlDtd:
        return node.textVal.size() > 160 ? node.textVal.left(157) + QStringLiteral("...") : node.textVal;
    case Node::XmlPI:
        return QStringLiteral("<?%1 %2?>").arg(node.key, node.textVal);
    }
    return QString();
}

QString nodeTypeLabel(const Node& node)
{
    switch (node.kind) {
    case Node::Null: return i18n::tr("空值");
    case Node::Bool: return i18n::tr("布尔");
    case Node::Number: return i18n::tr("数字");
    case Node::String: return i18n::tr("文本");
    case Node::Array: return i18n::tr("数组");
    case Node::Object: return i18n::tr("对象");
    case Node::XmlElement: return i18n::tr("元素");
    case Node::XmlText: return i18n::tr("文本");
    case Node::XmlCData: return QStringLiteral("CDATA");
    case Node::XmlComment: return i18n::tr("注释");
    case Node::XmlPI: return i18n::tr("处理指令");
    case Node::XmlDtd: return QStringLiteral("DTD");
    }
    return QString();
}

QString statusLabel(DiffStatus status)
{
    switch (status) {
    case DiffStatus::Equal: return i18n::tr("相同");
    case DiffStatus::Modified: return i18n::tr("修改");
    case DiffStatus::LeftOnly: return i18n::tr("仅左侧");
    case DiffStatus::RightOnly: return i18n::tr("仅右侧");
    }
    return QString();
}

bool parseDocument(const QString& input,
                   textcompare::StructuredFormat format,
                   Document* docOut)
{
    if (!docOut) return false;
    *docOut = Document();
    switch (format) {
    case textcompare::StructuredFormat::Json: return parseJsonDocument(input, docOut);
    case textcompare::StructuredFormat::Xml: return parseXmlDocument(input, docOut);
    case textcompare::StructuredFormat::Ini: return parseIniDocument(input, docOut);
    case textcompare::StructuredFormat::Yaml: return parseYamlDocument(input, docOut);
    case textcompare::StructuredFormat::Toml: return parseTomlDocument(input, docOut);
    default:
        docOut->error = i18n::tr("不支持的结构化格式。");
        return false;
    }
}

bool serializeDocument(const Document& doc, QString* out, QString* error)
{
    switch (doc.format) {
    case textcompare::StructuredFormat::Json: return serializeJsonDocument(doc, out, error);
    case textcompare::StructuredFormat::Xml: return serializeXmlDocument(doc, out, error);
    case textcompare::StructuredFormat::Ini: return serializeIniDocument(doc, out, error);
    case textcompare::StructuredFormat::Yaml: return serializeYamlDocument(doc, out, error);
    case textcompare::StructuredFormat::Toml: return serializeTomlDocument(doc, out, error);
    default:
        if (error) *error = i18n::tr("不支持的结构化序列化格式。");
        return false;
    }
}

bool canonicalizeText(const QString& input,
                      textcompare::StructuredFormat format,
                      QString* formattedOut,
                      QString* warningOut)
{
    if (!formattedOut) return false;
    if (format == textcompare::StructuredFormat::None || format == textcompare::StructuredFormat::Auto) {
        *formattedOut = input;
        return true;
    }
    Document doc;
    if (!parseDocument(input, format, &doc)) {
        if (warningOut) *warningOut = doc.error;
        return false;
    }
    return serializeDocument(doc, formattedOut, warningOut);
}

} // namespace semantic
