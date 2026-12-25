#include "structuredsemantic.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "toml.hpp"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>
#include <string>
#include <string_view>

namespace semantic {

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

QString formatTomlDouble(double d)
{
    if (std::isnan(d)) return QStringLiteral("nan");
    if (std::isinf(d)) return d < 0 ? QStringLiteral("-inf") : QStringLiteral("inf");
    char buf[64];
    const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), d);
    if (ec == std::errc{}) {
        return QString::fromLatin1(buf, static_cast<qsizetype>(ptr - buf));
    }
    return QString::number(d, 'g', 17);
}

template <typename T>
QString formatTomlTemporal(const T& temporal)
{
    std::ostringstream oss;
    oss << temporal;
    const std::string s = oss.str();
    return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}

bool convertTomlNode(const toml::node& src, Node* out, int depth, QString* err)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = zh("TOML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (const auto* tbl = src.as_table()) {
        out->kind = Node::Object;
        out->entries.reserve(static_cast<int>(tbl->size()));
        for (const auto& [k, v] : *tbl) {
            const std::string_view sv = k.str();
            const QString key = QString::fromUtf8(sv.data(), static_cast<qsizetype>(sv.size()));
            Node child;
            if (!convertTomlNode(v, &child, depth + 1, err)) return false;
            out->entries.append({key, std::move(child)});
        }
        return true;
    }
    if (const auto* arr = src.as_array()) {
        out->kind = Node::Array;
        out->children.reserve(static_cast<int>(arr->size()));
        for (const toml::node& elem : *arr) {
            Node child;
            if (!convertTomlNode(elem, &child, depth + 1, err)) return false;
            out->children.append(std::move(child));
        }
        return true;
    }
    if (const auto* b = src.as_boolean()) {
        out->kind = Node::Bool;
        out->boolVal = b->get();
        return true;
    }
    if (const auto* iv = src.as_integer()) {
        out->kind = Node::Number;
        out->textVal = QString::number(static_cast<qint64>(iv->get()));
        return true;
    }
    if (const auto* fv = src.as_floating_point()) {
        out->kind = Node::Number;
        out->textVal = formatTomlDouble(fv->get());
        return true;
    }
    if (const auto* sv = src.as_string()) {
        out->kind = Node::String;
        const std::string& s = sv->get();
        out->textVal = QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
        out->multiline = out->textVal.contains(QLatin1Char('\n'));
        return true;
    }
    if (const auto* dt = src.as_date_time()) {
        out->kind = Node::String;
        out->textVal = formatTomlTemporal(dt->get());
        return true;
    }
    if (const auto* d = src.as_date()) {
        out->kind = Node::String;
        out->textVal = formatTomlTemporal(d->get());
        return true;
    }
    if (const auto* t = src.as_time()) {
        out->kind = Node::String;
        out->textVal = formatTomlTemporal(t->get());
        return true;
    }
    out->kind = Node::Null;
    return true;
}

QString tomlKeySegment(const QString& key)
{
    static const QRegularExpression kBareKey(QStringLiteral("^[A-Za-z0-9_-]+$"));
    return kBareKey.match(key).hasMatch() ? key : jsonEscape(key);
}

bool tomlInlineValue(const Node& node, int depth, QString* outVal, QString* err)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = zh("TOML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    switch (node.kind) {
    case Node::Bool: *outVal = node.boolVal ? QStringLiteral("true") : QStringLiteral("false"); return true;
    case Node::Number: *outVal = node.textVal.isEmpty() ? QStringLiteral("0") : node.textVal; return true;
    case Node::Null: *outVal = QStringLiteral("\"\""); return true;
    case Node::String: *outVal = jsonEscape(node.textVal); return true;
    case Node::Array: {
        QStringList parts;
        parts.reserve(node.children.size());
        for (const Node& item : node.children) {
            QString sub;
            if (!tomlInlineValue(item, depth + 1, &sub, err)) return false;
            parts.append(sub);
        }
        *outVal = QLatin1Char('[') + parts.join(QStringLiteral(", ")) + QLatin1Char(']');
        return true;
    }
    case Node::Object: {
        QVector<QPair<QString, Node>> entries = node.entries;
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        QStringList parts;
        parts.reserve(entries.size());
        for (const auto& e : entries) {
            QString sub;
            if (!tomlInlineValue(e.second, depth + 1, &sub, err)) return false;
            parts.append(tomlKeySegment(e.first) + QStringLiteral(" = ") + sub);
        }
        *outVal = QStringLiteral("{ ") + parts.join(QStringLiteral(", ")) + QStringLiteral(" }");
        return true;
    }
    default:
        *outVal = jsonEscape(node.textVal);
        return true;
    }
}

bool isArrayOfTables(const Node& node)
{
    if (node.kind != Node::Array || node.children.isEmpty()) return false;
    for (const Node& item : node.children) {
        if (item.kind != Node::Object) return false;
    }
    return true;
}

bool emitTomlTable(const QString& tablePath,
                   const Node& obj,
                   int depth,
                   QString* out,
                   QString* err,
                   bool headerAlreadyEmitted = false)
{
    if (depth > kMaxSemanticDepth) {
        if (err) *err = zh("TOML 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxSemanticOutputChars) {
        if (err) *err = zh("TOML 展开体积超过上限，已回退为原始文本");
        return false;
    }
    QVector<QPair<QString, Node>> scalars, tables, arrayTables;
    for (const auto& e : obj.entries) {
        if (e.second.kind == Node::Object) tables.append(e);
        else if (isArrayOfTables(e.second)) arrayTables.append(e);
        else scalars.append(e);
    }
    const auto byKey = [](const auto& a, const auto& b) { return a.first < b.first; };
    std::sort(scalars.begin(), scalars.end(), byKey);
    std::sort(tables.begin(), tables.end(), byKey);
    std::sort(arrayTables.begin(), arrayTables.end(), byKey);

    if (!headerAlreadyEmitted && !tablePath.isEmpty()
        && (!scalars.isEmpty() || (tables.isEmpty() && arrayTables.isEmpty()))) {
        if (!out->isEmpty()) out->append(QLatin1Char('\n'));
        out->append(QLatin1Char('[') + tablePath + QStringLiteral("]\n"));
    }
    for (const auto& kv : scalars) {
        QString valStr;
        if (!tomlInlineValue(kv.second, depth + 1, &valStr, err)) return false;
        out->append(tomlKeySegment(kv.first) + QStringLiteral(" = ") + valStr + QLatin1Char('\n'));
    }
    for (const auto& arr : arrayTables) {
        const QString fullPath = tablePath.isEmpty()
            ? tomlKeySegment(arr.first)
            : tablePath + QLatin1Char('.') + tomlKeySegment(arr.first);
        for (const Node& item : arr.second.children) {
            if (!out->isEmpty()) out->append(QLatin1Char('\n'));
            out->append(QStringLiteral("[[") + fullPath + QStringLiteral("]]\n"));
            if (!emitTomlTable(fullPath, item, depth + 1, out, err, true)) return false;
        }
    }
    for (const auto& tbl : tables) {
        const QString fullPath = tablePath.isEmpty()
            ? tomlKeySegment(tbl.first)
            : tablePath + QLatin1Char('.') + tomlKeySegment(tbl.first);
        if (!emitTomlTable(fullPath, tbl.second, depth + 1, out, err, false)) return false;
    }
    return true;
}

} // namespace

bool parseTomlDocument(const QString& input, Document* docOut)
{
    docOut->format = textcompare::StructuredFormat::Toml;
    docOut->ok = false;
    docOut->error.clear();
    if (input.size() > kMaxSemanticInputChars) {
        docOut->error = zh("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }

    const QByteArray utf8 = input.toUtf8();
    const std::string_view sv(utf8.constData(), static_cast<size_t>(utf8.size()));
    const toml::parse_result parsed = toml::parse(sv);
    if (!parsed) {
        const toml::parse_error& pe = parsed.error();
        const std::string_view desc = pe.description();
        const auto line = pe.source().begin.line;
        docOut->error = zh("TOML 解析失败（第 %1 行：%2），已回退为原始文本")
                            .arg(static_cast<qint64>(line))
                            .arg(QString::fromUtf8(desc.data(), static_cast<qsizetype>(desc.size())));
        return false;
    }

    Node root;
    QString convErr;
    if (!convertTomlNode(parsed.table(), &root, 0, &convErr)) {
        docOut->error = !convErr.isEmpty() ? convErr : zh("TOML 解析失败，已回退为原始文本");
        return false;
    }
    docOut->root = std::move(root);
    docOut->ok = true;
    return true;
}

bool serializeTomlDocument(const Document& doc, QString* out, QString* error)
{
    if (!out) return false;
    out->clear();
    out->reserve(1024);
    if (!emitTomlTable(QString(), doc.root, 0, out, error)) return false;
    if (!out->isEmpty() && !out->endsWith(QLatin1Char('\n'))) out->append(QLatin1Char('\n'));
    return true;
}

} // namespace semantic
