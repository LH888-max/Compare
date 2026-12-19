#include "htmltableparser.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QString>
#include <QVector>

namespace {

constexpr int kMaxTableNestingDepth = 64;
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

QString decodeHtml(const QByteArray& raw)
{
    // Respect explicit GBK/GB18030 meta charset when no BOM is present.
    const QByteArray head = raw.left(4096).toLower();
    if (!raw.startsWith("\xEF\xBB\xBF") && !raw.startsWith("\xFF\xFE") && !raw.startsWith("\xFE\xFF")
        && (head.contains("charset=gb18030") || head.contains("charset=gbk")
            || head.contains("charset=gb2312") || head.contains("charset=\"gb"))) {
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        bool hasBom = false;
        if (!textcodec::detectEncoding(raw, &enc, &hasBom) || enc != textcodec::Encoding::Utf8) {
            return textcodec::decodeLine(raw, textcodec::Encoding::Gb18030);
        }
    }
    QString decoded;
    if (textcodec::decodeBytes(raw, &decoded)) {
        return decoded;
    }
    return textcodec::decodePreview(raw, false);
}

QString decodeHtmlEntities(QStringView raw)
{
    if (!raw.contains(QLatin1Char('&'))) {
        return raw.toString();
    }
    QString out;
    out.reserve(raw.size());
    const qsizetype n = raw.size();
    qsizetype i = 0;
    while (i < n) {
        if (raw.at(i) != QLatin1Char('&')) {
            out.append(raw.at(i));
            ++i;
            continue;
        }
        const qsizetype semi = raw.indexOf(QLatin1Char(';'), i + 1);
        if (semi > i + 1 && semi - i <= 20) {
            const QStringView ent = raw.mid(i + 1, semi - i - 1);
            if (ent == u"ZeroWidthSpace" || ent == u"zwnj" || ent == u"zwj") { i = semi + 1; continue; }
            if (ent == u"amp" || ent == u"AMP") { out.append(QLatin1Char('&')); i = semi + 1; continue; }
            if (ent == u"lt" || ent == u"LT") { out.append(QLatin1Char('<')); i = semi + 1; continue; }
            if (ent == u"gt" || ent == u"GT") { out.append(QLatin1Char('>')); i = semi + 1; continue; }
            if (ent == u"quot" || ent == u"QUOT") { out.append(QLatin1Char('"')); i = semi + 1; continue; }
            if (ent == u"apos" || ent == u"#39") { out.append(QLatin1Char('\'')); i = semi + 1; continue; }
            if (ent == u"nbsp") { out.append(QLatin1Char(' ')); i = semi + 1; continue; }
            if (ent == u"mdash") { out.append(QChar(0x2014)); i = semi + 1; continue; }
            if (ent == u"ndash") { out.append(QChar(0x2013)); i = semi + 1; continue; }
            if (ent == u"yen") { out.append(QChar(0x00A5)); i = semi + 1; continue; }
            if (ent == u"copy") { out.append(QChar(0x00A9)); i = semi + 1; continue; }
            if (ent.startsWith(QLatin1Char('#'))) {
                bool ok = false;
                uint cp = 0;
                if (ent.size() > 2 && (ent.at(1) == QLatin1Char('x') || ent.at(1) == QLatin1Char('X'))) {
                    cp = ent.mid(2).toUInt(&ok, 16);
                } else {
                    cp = ent.mid(1).toUInt(&ok, 10);
                }
                if (ok && cp > 0 && cp <= 0x10FFFFu) {
                    if (cp <= 0xFFFFu) {
                        out.append(QChar(static_cast<char16_t>(cp)));
                    } else {
                        out.append(QString::fromUcs4(reinterpret_cast<const char32_t*>(&cp), 1));
                    }
                    i = semi + 1;
                    continue;
                }
            }
        }
        out.append(QLatin1Char('&'));
        ++i;
    }
    return out;
}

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

void appendNormalizedText(QString* cell, QStringView chunk)
{
    if (chunk.isEmpty()) return;
    const QString decoded = decodeHtmlEntities(chunk);
    bool lastWasSpace = cell->isEmpty() || cell->endsWith(QLatin1Char(' ')) || cell->endsWith(QLatin1Char('\n'));
    for (const QChar ch : decoded) {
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

int parseSpanAttribute(QStringView attrs, QStringView attrName)
{
    const qsizetype n = attrs.size();
    qsizetype i = 0;
    while (i < n) {
        while (i < n && attrs.at(i).isSpace()) ++i;
        const qsizetype nameStart = i;
        while (i < n && !attrs.at(i).isSpace() && attrs.at(i) != QLatin1Char('=')
               && attrs.at(i) != QLatin1Char('/')) {
            ++i;
        }
        if (i == nameStart) {
            ++i;
            continue;
        }
        const QStringView name = attrs.mid(nameStart, i - nameStart);
        while (i < n && attrs.at(i).isSpace()) ++i;
        QStringView val;
        if (i < n && attrs.at(i) == QLatin1Char('=')) {
            ++i;
            while (i < n && attrs.at(i).isSpace()) ++i;
            if (i < n && (attrs.at(i) == QLatin1Char('"') || attrs.at(i) == QLatin1Char('\''))) {
                const QChar quote = attrs.at(i++);
                const qsizetype valStart = i;
                while (i < n && attrs.at(i) != quote) ++i;
                val = attrs.mid(valStart, i - valStart);
                if (i < n) ++i;
            } else {
                const qsizetype valStart = i;
                while (i < n && !attrs.at(i).isSpace() && attrs.at(i) != QLatin1Char('/')) ++i;
                val = attrs.mid(valStart, i - valStart);
            }
        }
        if (name.compare(attrName, Qt::CaseInsensitive) == 0) {
            bool ok = false;
            const int parsed = val.trimmed().toInt(&ok);
            if (ok && parsed >= 1) {
                return qMin(parsed, kMaxSpan);
            }
            return 1;
        }
    }
    return 1;
}

qsizetype findTagClose(const QString& html, qsizetype start)
{
    const qsizetype n = html.size();
    QChar quote;
    for (qsizetype i = start; i < n; ++i) {
        const QChar ch = html.at(i);
        if (!quote.isNull()) {
            if (ch == quote) quote = QChar();
            continue;
        }
        if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
            quote = ch;
        } else if (ch == QLatin1Char('>')) {
            return i;
        }
    }
    return n;
}

qsizetype skipRawElement(const QString& html, qsizetype pos, QStringView tagLower)
{
    const QString closeNeedle = QStringLiteral("</") + tagLower.toString();
    const qsizetype n = html.size();
    qsizetype cur = pos;
    while (cur < n) {
        const qsizetype hit = html.indexOf(closeNeedle, cur, Qt::CaseInsensitive);
        if (hit < 0) return n;
        const qsizetype after = hit + closeNeedle.size();
        if (after >= n) return n;
        const QChar boundary = html.at(after);
        if (boundary == QLatin1Char('>') || boundary.isSpace() || boundary == QLatin1Char('/')) {
            const qsizetype gt = html.indexOf(QLatin1Char('>'), after);
            return gt >= 0 ? (gt + 1) : n;
        }
        cur = after;
    }
    return n;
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

struct ActiveTableFrame {
    int tableIdx = -1;
    bool inRow = false;
    bool inCell = false;
    RawCell currentCell;
};

QVector<RawTable> parseHtmlTables(const QString& html)
{
    QVector<RawTable> tables;
    QVector<ActiveTableFrame> stack;
    const qsizetype n = html.size();
    qsizetype pos = 0;

    auto closeCell = [&](ActiveTableFrame& f) {
        if (!f.inCell) return;
        f.currentCell.text = finalizeCellText(f.currentCell.text);
        if (!f.inRow) {
            tables[f.tableIdx].rows.append(QVector<RawCell>());
            f.inRow = true;
        }
        tables[f.tableIdx].rows.last().append(f.currentCell);
        f.currentCell = RawCell();
        f.inCell = false;
    };

    auto closeRow = [&](ActiveTableFrame& f) {
        closeCell(f);
        f.inRow = false;
    };

    while (pos < n) {
        const qsizetype lt = html.indexOf(QLatin1Char('<'), pos);
        if (lt < 0) {
            if (!stack.isEmpty() && stack.last().inCell) {
                appendNormalizedText(&stack.last().currentCell.text, QStringView(html).mid(pos));
            }
            break;
        }
        if (lt > pos && !stack.isEmpty() && stack.last().inCell) {
            appendNormalizedText(&stack.last().currentCell.text, QStringView(html).mid(pos, lt - pos));
        }

        if (lt + 3 < n && html.mid(lt, 4) == QLatin1String("<!--")) {
            const qsizetype endComment = html.indexOf(QLatin1String("-->"), lt + 4);
            pos = endComment >= 0 ? (endComment + 3) : n;
            continue;
        }
        if (lt + 1 < n && (html.at(lt + 1) == QLatin1Char('!') || html.at(lt + 1) == QLatin1Char('?'))) {
            const qsizetype gt = html.indexOf(QLatin1Char('>'), lt + 2);
            pos = gt >= 0 ? (gt + 1) : n;
            continue;
        }

        const qsizetype gt = findTagClose(html, lt + 1);
        const qsizetype tagEnd = gt;
        pos = (gt < n) ? (gt + 1) : n;

        qsizetype p = lt + 1;
        while (p < tagEnd && html.at(p).isSpace()) ++p;
        if (p >= tagEnd) continue;
        const bool closing = (html.at(p) == QLatin1Char('/'));
        if (closing) {
            ++p;
            while (p < tagEnd && html.at(p).isSpace()) ++p;
        }
        const qsizetype nameStart = p;
        while (p < tagEnd && !html.at(p).isSpace() && html.at(p) != QLatin1Char('/')) ++p;
        if (p == nameStart) continue;
        const QString tag = QStringView(html).mid(nameStart, p - nameStart).toString().toLower();
        const bool selfClosing = !closing && tagEnd > lt + 1 && html.at(tagEnd - 1) == QLatin1Char('/');

        if (!closing && !selfClosing
            && (tag == QLatin1String("script") || tag == QLatin1String("style")
                || tag == QLatin1String("svg") || tag == QLatin1String("noscript")
                || tag == QLatin1String("template"))) {
            pos = skipRawElement(html, pos, tag);
            continue;
        }

        if (tag == QLatin1String("table")) {
            if (!closing) {
                if (stack.size() < kMaxTableNestingDepth) {
                    const int idx = tables.size();
                    tables.append(RawTable());
                    stack.append({idx, false, false, RawCell()});
                }
            } else if (!stack.isEmpty()) {
                closeRow(stack.last());
                stack.removeLast();
            }
            continue;
        }

        if (stack.isEmpty()) continue;
        ActiveTableFrame& top = stack.last();

        if (tag == QLatin1String("tr")) {
            if (!closing) {
                closeRow(top);
                tables[top.tableIdx].rows.append(QVector<RawCell>());
                top.inRow = true;
            } else {
                closeRow(top);
            }
        } else if (tag == QLatin1String("td") || tag == QLatin1String("th")) {
            if (!closing) {
                closeCell(top);
                if (!top.inRow) {
                    tables[top.tableIdx].rows.append(QVector<RawCell>());
                    top.inRow = true;
                }
                const QStringView attrSlice = QStringView(html).mid(p, tagEnd - p);
                top.currentCell = RawCell();
                top.currentCell.rowSpan = parseSpanAttribute(attrSlice, u"rowspan");
                top.currentCell.colSpan = parseSpanAttribute(attrSlice, u"colspan");
                top.inCell = true;
                if (selfClosing) {
                    closeCell(top);
                }
            } else {
                closeCell(top);
            }
        } else if (top.inCell) {
            const bool lineBreak = (tag == QLatin1String("br") && !closing)
                || (closing && (tag == QLatin1String("p") || tag == QLatin1String("div")
                                || tag == QLatin1String("li") || tag == QLatin1String("h1")
                                || tag == QLatin1String("h2") || tag == QLatin1String("h3")
                                || tag == QLatin1String("h4") || tag == QLatin1String("h5")
                                || tag == QLatin1String("h6")));
            if (lineBreak && !top.currentCell.text.isEmpty()
                && !top.currentCell.text.endsWith(QLatin1Char('\n'))) {
                top.currentCell.text.append(QLatin1Char('\n'));
            }
        }
    }

    while (!stack.isEmpty()) {
        closeRow(stack.last());
        stack.removeLast();
    }
    for (RawTable& table : tables) {
        computeTableDimensions(&table);
    }
    return tables;
}

bool readHtmlSource(const QString& htmlPath, QString* htmlOut, QString* error)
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
    *htmlOut = decodeHtml(data);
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
    QString html;
    if (!readHtmlSource(htmlPath, &html, error)) {
        return QStringList();
    }
    const QVector<RawTable> tables = parseHtmlTables(html);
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
    QString html;
    if (!readHtmlSource(htmlPath, &html, error)) {
        return false;
    }
    const QVector<RawTable> tables = parseHtmlTables(html);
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
