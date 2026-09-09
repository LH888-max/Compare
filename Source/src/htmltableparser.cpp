#include "htmltableparser.h"

#include <QFile>
#include <QFileInfo>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

#include <functional>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString cellText(const QTextTableCell& cell)
{
    QTextCursor cursor = cell.firstCursorPosition();
    const QTextCursor end = cell.lastCursorPosition();
    cursor.setPosition(end.position(), QTextCursor::KeepAnchor);
    QString value = cursor.selectedText();
    value.replace(QChar(0x2028), QLatin1Char('\n'));
    value.replace(QChar(0x2029), QLatin1Char('\n'));
    value.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return value;
}

QByteArray encodedField(const QString& value)
{
    QString normalized = value;
    const bool quoted = normalized.contains(QLatin1Char('"'))
        || normalized.contains(QLatin1Char('\t'))
        || normalized.contains(QLatin1Char('\n'));
    if (quoted) {
        normalized.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        normalized.prepend(QLatin1Char('"'));
        normalized.append(QLatin1Char('"'));
    }
    return normalized.toUtf8();
}

QVector<QTextTable*> findTables(QTextFrame* frame)
{
    QVector<QTextTable*> tables;
    if (!frame) {
        return tables;
    }
    std::function<void(QTextFrame*)> visit = [&](QTextFrame* current) {
        for (QTextFrame* child : current->childFrames()) {
            if (QTextTable* table = qobject_cast<QTextTable*>(child)) {
                tables.append(table);
            } else {
                visit(child);
            }
        }
    };
    visit(frame);
    return tables;
}

} // namespace

namespace htmltable {

bool isHtmlPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("html") || suffix == QStringLiteral("htm");
}

bool convertToTabSeparated(const QString& htmlPath,
                           const QString& outputPath,
                           bool hasHeader,
                           QString* error)
{
    Q_UNUSED(hasHeader);
    const QFileInfo inputInfo(htmlPath);
    if (!inputInfo.exists() || !inputInfo.isFile()) {
        if (error) *error = text("HTML 表格文件不存在：") + htmlPath;
        return false;
    }
    if (inputInfo.size() > kMaximumHtmlBytes) {
        if (error) {
            *error = text("HTML 表格文件超过 64 MiB 读取上限：") + htmlPath;
        }
        return false;
    }

    QFile input(htmlPath);
    if (!input.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 HTML 表格文件：") + htmlPath;
        return false;
    }
    QByteArray data = input.read(kMaximumHtmlBytes + 1);
    if (data.size() > kMaximumHtmlBytes) {
        if (error) {
            *error = text("HTML 表格文件超过 64 MiB 读取上限：") + htmlPath;
        }
        return false;
    }
    if (!input.atEnd()) {
        if (error) *error = text("读取 HTML 表格文件失败：") + htmlPath;
        return false;
    }
    if (data.startsWith(QByteArray::fromHex("EFBBBF"))) {
        data.remove(0, 3);
    }
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString html = decoder(data);
    if (decoder.hasError()) {
        if (error) *error = text("当前 HTML 表格只支持 UTF-8 编码：") + htmlPath;
        return false;
    }

    QTextDocument document;
    document.setHtml(html);
    const QVector<QTextTable*> tables = findTables(document.rootFrame());
    if (tables.isEmpty()) {
        if (error) *error = text("HTML 文件中没有找到表格：") + htmlPath;
        return false;
    }
    if (tables.size() != 1) {
        if (error) {
            *error = text("HTML 文件包含多个表格，当前版本只支持单个表格：") + htmlPath;
        }
        return false;
    }

    const QTextTable* table = tables.first();
    if (table->rows() <= 0 || table->columns() <= 0) {
        if (error) *error = text("HTML 表格没有可比较的行或列：") + htmlPath;
        return false;
    }
    QByteArray converted;
    for (int row = 0; row < table->rows(); ++row) {
        if (row > 0) converted.append('\n');
        for (int column = 0; column < table->columns(); ++column) {
            if (column > 0) converted.append('\t');
            const QTextTableCell cell = table->cellAt(row, column);
            if (!cell.isValid() || cell.rowSpan() != 1 || cell.columnSpan() != 1) {
                if (error) {
                    *error = text("HTML 表格包含合并单元格，当前版本只支持普通单元格：")
                        + htmlPath;
                }
                return false;
            }
            converted.append(encodedField(cellText(cell)));
        }
    }

    QFile output(outputPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || output.write(converted) != converted.size()) {
        if (error) *error = text("无法写入 HTML 表格转换临时文件：") + outputPath;
        return false;
    }
    return true;
}

} // namespace htmltable
