#include "htmltableparser.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include "lexbor/dom/interfaces/element.h"
#include "lexbor/dom/interfaces/node.h"
#include "lexbor/dom/interfaces/text.h"
#include "lexbor/html/interfaces/document.h"
#include "lexbor/tag/const.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QString>
#include <QVector>

namespace {

constexpr int kMaxTableNestingDepth = 64;
constexpr int kMaxDomDepth = 256;
constexpr int kMaxSpan = 4096;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray encodedField(const QString& value)
{
    QString normalized = value;
    const bool quoted = normalized.contains(QLatin1Char('"'))
        || normalized.contains(QLatin1Char('\t'))
        || normalized.contains(QLatin1Char('\n'))
        || normalized.contains(QLatin1Char('\r'));
    if (quoted) {
        normalized.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        normalized.prepend(QLatin1Char('"'));
        normalized.append(QLatin1Char('"'));
    }
    return normalized.toUtf8();
}

QByteArray decodeHtmlToUtf8(const QByteArray& raw)
{
    // Respect explicit GBK/GB18030 meta charset when no BOM is present.
    const QByteArray head = raw.left(4096).toLower();
    if (!raw.startsWith("\xEF\xBB\xBF") && !raw.startsWith("\xFF\xFE") && !raw.startsWith("\xFE\xFF")
        && (head.contains("charset=gb18030") || head.contains("charset=gbk")
            || head.contains("charset=gb2312") || head.contains("charset=\"gb"))) {
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        bool hasBom = false;
        if (!textcodec::detectEncoding(raw, &enc, &hasBom) || enc != textcodec::Encoding::Utf8) {
            return textcodec::decodeLine(raw, textcodec::Encoding::Gb18030).toUtf8();
        }
    }
    QString decoded;
    if (textcodec::decodeBytes(raw, &decoded)) {
        return decoded.toUtf8();
    }
    return textcodec::decodePreview(raw, false).toUtf8();
}

struct ScopedHtmlDoc {
    lxb_html_document_t* doc = nullptr;
    ~ScopedHtmlDoc() { if (doc) lxb_html_document_destroy(doc); }
};

struct RawCell {
    QString text;
    int rowSpan = 1;
    int colSpan = 1;
};

struct RawTable {
    QVector<QVector<RawCell>> rows;
    int computedRows = 0;
    int computedCols = 0;
};

bool isIgnoredElementTag(lxb_tag_id_t tagId)
{
    return tagId == LXB_TAG_SCRIPT
        || tagId == LXB_TAG_STYLE
        || tagId == LXB_TAG_SVG
        || tagId == LXB_TAG_NOSCRIPT
        || tagId == LXB_TAG_TEMPLATE;
}

bool isBlockBreakTag(lxb_tag_id_t tagId)
{
    return tagId == LXB_TAG_P
        || tagId == LXB_TAG_DIV
        || tagId == LXB_TAG_LI
        || tagId == LXB_TAG_H1
        || tagId == LXB_TAG_H2
        || tagId == LXB_TAG_H3
        || tagId == LXB_TAG_H4
        || tagId == LXB_TAG_H5
        || tagId == LXB_TAG_H6;
}

void appendNormalizedText(QString* cell, const QString& chunk)
{
    if (chunk.isEmpty()) return;
    bool lastWasSpace = cell->isEmpty() || cell->endsWith(QLatin1Char(' ')) || cell->endsWith(QLatin1Char('\n'));
    for (const QChar ch : chunk) {
        const ushort u = ch.unicode();
        if (u == 0x200Bu || u == 0x200Cu || u == 0x200Du) {
            continue;
        }
        if (u == 0x00A0u) {
            // Normalize non-breaking space (&nbsp;) consistently as a regular space
            if (!lastWasSpace) {
                cell->append(QLatin1Char(' '));
                lastWasSpace = true;
            }
            continue;
        }
        if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')
            || ch == QLatin1Char('\t') || ch == QLatin1Char(' ')) {
            if (!lastWasSpace) {
                cell->append(QLatin1Char(' '));
                lastWasSpace = true;
            }
        } else {
            cell->append(ch);
            lastWasSpace = false;
        }
    }
}

QString finalizeCellText(const QString& raw)
{
    QStringList lines = raw.split(QLatin1Char('\n'));
    for (QString& line : lines) {
        line = line.trimmed();
    }
    while (!lines.isEmpty() && lines.first().isEmpty()) lines.removeFirst();
    while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    return lines.join(QLatin1Char('\n'));
}

int readSpanAttr(lxb_dom_element_t* elem, const char* name, size_t nameLen)
{
    size_t valLen = 0;
    const lxb_char_t* val = lxb_dom_element_get_attribute(
        elem, reinterpret_cast<const lxb_char_t*>(name), nameLen, &valLen);
    if (!val || valLen == 0) return 1;
    const QString s = QString::fromUtf8(reinterpret_cast<const char*>(val),
                                        static_cast<qsizetype>(valLen)).trimmed();
    bool ok = false;
    const int parsed = s.toInt(&ok);
    if (ok && parsed >= 1) {
        return qMin(parsed, kMaxSpan);
    }
    return 1;
}

void extractCellText(lxb_dom_node_t* node, QString* out, int depth)
{
    if (!node || depth > kMaxDomDepth) return;
    for (lxb_dom_node_t* child = node->first_child; child != nullptr; child = child->next) {
        if (child->type == LXB_DOM_NODE_TYPE_TEXT) {
            auto* txt = lxb_dom_interface_text(child);
            if (txt && txt->char_data.data.data && txt->char_data.data.length > 0) {
                const QString s = QString::fromUtf8(
                    reinterpret_cast<const char*>(txt->char_data.data.data),
                    static_cast<qsizetype>(txt->char_data.data.length));
                appendNormalizedText(out, s);
            }
        } else if (child->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            const lxb_tag_id_t tagId = child->local_name;
            if (isIgnoredElementTag(tagId) || tagId == LXB_TAG_TABLE) {
                continue;
            }
            if (tagId == LXB_TAG_BR) {
                if (!out->isEmpty() && !out->endsWith(QLatin1Char('\n'))) {
                    out->append(QLatin1Char('\n'));
                }
                continue;
            }
            extractCellText(child, out, depth + 1);
            if (isBlockBreakTag(tagId) && !out->isEmpty() && !out->endsWith(QLatin1Char('\n'))) {
                out->append(QLatin1Char('\n'));
            }
        }
    }
}

void collectRowCells(lxb_dom_node_t* trNode, QVector<RawCell>* rowOut)
{
    for (lxb_dom_node_t* child = trNode->first_child; child != nullptr; child = child->next) {
        if (child->type != LXB_DOM_NODE_TYPE_ELEMENT) continue;
        const lxb_tag_id_t tagId = child->local_name;
        if (tagId == LXB_TAG_TD || tagId == LXB_TAG_TH) {
            auto* elem = lxb_dom_interface_element(child);
            RawCell cell;
            cell.rowSpan = readSpanAttr(elem, "rowspan", 7);
            cell.colSpan = readSpanAttr(elem, "colspan", 7);
            QString rawText;
            extractCellText(child, &rawText, 0);
            cell.text = finalizeCellText(rawText);
            rowOut->append(std::move(cell));
        }
    }
}

void collectTableRows(lxb_dom_node_t* container, RawTable* table, int depth)
{
    if (!container || depth > kMaxDomDepth) return;
    for (lxb_dom_node_t* child = container->first_child; child != nullptr; child = child->next) {
        if (child->type != LXB_DOM_NODE_TYPE_ELEMENT) continue;
        const lxb_tag_id_t tagId = child->local_name;
        if (isIgnoredElementTag(tagId) || tagId == LXB_TAG_TABLE) {
            continue;
        }
        if (tagId == LXB_TAG_TR) {
            QVector<RawCell> row;
            collectRowCells(child, &row);
            table->rows.append(std::move(row));
        } else if (tagId == LXB_TAG_THEAD || tagId == LXB_TAG_TBODY || tagId == LXB_TAG_TFOOT) {
            collectTableRows(child, table, depth + 1);
        }
    }
}

quint64 gridKey(int row, int col)
{
    return (static_cast<quint64>(static_cast<quint32>(row)) << 32)
        | static_cast<quint64>(static_cast<quint32>(col));
}

void computeTableDimensions(RawTable* table)
{
    QHash<quint64, bool> occupied;
    int maxRow = 0;
    int maxCol = 0;
    quint64 trackedCells = 0;
    bool overflowed = false;
    for (int r = 0; r < table->rows.size() && !overflowed; ++r) {
        int c = 0;
        for (const RawCell& cell : table->rows.at(r)) {
            while (occupied.contains(gridKey(r, c))) ++c;
            const int rSpan = qBound(1, cell.rowSpan, kMaxSpan);
            const int cSpan = qBound(1, cell.colSpan, kMaxSpan);
            const quint64 spanCells = static_cast<quint64>(rSpan) * static_cast<quint64>(cSpan);
            if (spanCells > htmltable::kMaxCells || trackedCells + spanCells > htmltable::kMaxCells) {
                maxRow = qMax(maxRow, r + rSpan);
                maxCol = qMax(maxCol, c + cSpan);
                overflowed = true;
                break;
            }
            trackedCells += spanCells;
            for (int dr = 0; dr < rSpan; ++dr) {
                for (int dc = 0; dc < cSpan; ++dc) {
                    occupied.insert(gridKey(r + dr, c + dc), true);
                }
            }
            maxRow = qMax(maxRow, r + rSpan);
            maxCol = qMax(maxCol, c + cSpan);
            c += cSpan;
        }
        maxRow = qMax(maxRow, r + 1);
    }
    table->computedRows = maxRow;
    table->computedCols = maxCol;
}

void walkDomForTables(lxb_dom_node_t* node,
                      QVector<RawTable>* tables,
                      int tableDepth,
                      int domDepth)
{
    if (!node || domDepth > kMaxDomDepth) return;
    for (lxb_dom_node_t* child = node->first_child; child != nullptr; child = child->next) {
        if (child->type != LXB_DOM_NODE_TYPE_ELEMENT) continue;
        const lxb_tag_id_t tagId = child->local_name;
        if (isIgnoredElementTag(tagId)) continue;
        if (tagId == LXB_TAG_TABLE) {
            if (tableDepth < kMaxTableNestingDepth) {
                RawTable tbl;
                collectTableRows(child, &tbl, 0);
                computeTableDimensions(&tbl);
                tables->append(std::move(tbl));
                walkDomForTables(child, tables, tableDepth + 1, domDepth + 1);
            }
        } else {
            walkDomForTables(child, tables, tableDepth, domDepth + 1);
        }
    }
}

QVector<RawTable> parseHtmlTables(const QByteArray& utf8Html)
{
    QVector<RawTable> tables;
    ScopedHtmlDoc scoped;
    scoped.doc = lxb_html_document_create();
    if (!scoped.doc) return tables;

    const lxb_status_t st = lxb_html_document_parse(
        scoped.doc,
        reinterpret_cast<const lxb_char_t*>(utf8Html.constData()),
        static_cast<size_t>(utf8Html.size()));
    if (st != LXB_STATUS_OK) return tables;

    walkDomForTables(lxb_dom_interface_node(scoped.doc), &tables, 0, 0);
    return tables;
}

bool readHtmlSource(const QString& htmlPath, QByteArray* utf8Out, QString* error)
{
    const QFileInfo inputInfo(htmlPath);
    if (!inputInfo.exists() || !inputInfo.isFile()) {
        if (error) *error = text("HTML 表格文件不存在：") + htmlPath;
        return false;
    }
    if (inputInfo.size() > htmltable::kMaximumHtmlBytes) {
        if (error) *error = text("HTML 表格文件超过 64 MiB 读取上限：") + htmlPath;
        return false;
    }
    QFile input(htmlPath);
    if (!input.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 HTML 表格文件：") + htmlPath;
        return false;
    }
    const QByteArray data = input.read(htmltable::kMaximumHtmlBytes + 1);
    if (data.size() > htmltable::kMaximumHtmlBytes) {
        if (error) *error = text("HTML 表格文件超过 64 MiB 读取上限：") + htmlPath;
        return false;
    }
    if (!input.atEnd()) {
        if (error) *error = text("读取 HTML 表格文件失败：") + htmlPath;
        return false;
    }
    *utf8Out = decodeHtmlToUtf8(data);
    return true;
}

} // namespace

namespace htmltable {

bool isHtmlPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("html") || suffix == QStringLiteral("htm");
}

QStringList tableNames(const QString& htmlPath, QString* error)
{
    QByteArray htmlUtf8;
    if (!readHtmlSource(htmlPath, &htmlUtf8, error)) {
        return QStringList();
    }
    const QVector<RawTable> tables = parseHtmlTables(htmlUtf8);
    QStringList names;
    names.reserve(tables.size());
    for (int i = 0; i < tables.size(); ++i) {
        const RawTable& t = tables.at(i);
        names.append(text("表格 %1 (%2 行 × %3 列)")
                         .arg(i + 1)
                         .arg(t.computedRows)
                         .arg(t.computedCols));
    }
    return names;
}

bool convertToTabSeparated(const QString& htmlPath,
                           const QString& outputPath,
                           bool hasHeader,
                           QString* error,
                           const ParseOptions& options)
{
    Q_UNUSED(hasHeader);
    QByteArray htmlUtf8;
    if (!readHtmlSource(htmlPath, &htmlUtf8, error)) {
        return false;
    }
    const QVector<RawTable> tables = parseHtmlTables(htmlUtf8);
    if (tables.isEmpty()) {
        if (error) *error = text("HTML 文件中没有找到表格：") + htmlPath;
        return false;
    }
    if (options.tableIndex < 0 || options.tableIndex >= tables.size()) {
        if (error) {
            *error = text("HTML 表格序号超出范围（共 %1 个表格）：")
                         .arg(tables.size()) + htmlPath;
        }
        return false;
    }

    const RawTable& table = tables.at(options.tableIndex);
    if (table.computedRows <= 0 || table.computedCols <= 0) {
        if (error) *error = text("HTML 表格没有可比较的行或列：") + htmlPath;
        return false;
    }
    const quint64 cellCount = static_cast<quint64>(table.computedRows)
        * static_cast<quint64>(table.computedCols);
    if (cellCount > kMaxCells) {
        if (error) *error = text("HTML 表格超过 1000000 个单元格读取上限：") + htmlPath;
        return false;
    }

    QHash<quint64, QString> grid;
    QHash<quint64, bool> occupied;
    for (int r = 0; r < table.rows.size(); ++r) {
        int c = 0;
        for (const RawCell& cell : table.rows.at(r)) {
            while (occupied.contains(gridKey(r, c))) ++c;
            const int rSpan = qBound(1, cell.rowSpan, kMaxSpan);
            const int cSpan = qBound(1, cell.colSpan, kMaxSpan);
            for (int dr = 0; dr < rSpan; ++dr) {
                for (int dc = 0; dc < cSpan; ++dc) {
                    const quint64 key = gridKey(r + dr, c + dc);
                    occupied.insert(key, true);
                    if ((dr == 0 && dc == 0) || options.expandMerged) {
                        if (!cell.text.isEmpty()) {
                            grid.insert(key, cell.text);
                        }
                    }
                }
            }
            c += cSpan;
        }
    }

    QByteArray converted;
    converted.reserve(static_cast<qsizetype>(qMin<quint64>(cellCount * 16ull, 16ull * 1024ull * 1024ull)));
    for (int row = 0; row < table.computedRows; ++row) {
        if (row > 0) converted.append('\n');
        for (int column = 0; column < table.computedCols; ++column) {
            if (column > 0) converted.append('\t');
            const auto it = grid.constFind(gridKey(row, column));
            if (it != grid.constEnd() && !it.value().isEmpty()) {
                converted.append(encodedField(it.value()));
            }
        }
    }

    QString writeError;
    if (!atomicwriter::writeBytes(outputPath, converted, &writeError)) {
        if (error) {
            *error = writeError.isEmpty()
                ? text("无法写入 HTML 表格转换临时文件：") + outputPath
                : text("无法写入 HTML 表格转换临时文件：") + writeError;
        }
        return false;
    }
    return true;
}

} // namespace htmltable
