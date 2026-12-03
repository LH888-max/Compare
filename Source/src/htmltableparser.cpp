#include "htmltableparser.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTextCodec>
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

QString decodeHtml(const QByteArray& raw)
{
    if (raw.startsWith(QByteArray::fromHex("EFBBBF"))) {
        return QString::fromUtf8(raw.constData() + 3, raw.size() - 3);
    }
    if (raw.startsWith(QByteArray::fromHex("FFFE"))) {
        QStringDecoder decoder(QStringDecoder::Utf16LE);
        return decoder(raw.mid(2));
    }
    if (raw.startsWith(QByteArray::fromHex("FEFF"))) {
        QStringDecoder decoder(QStringDecoder::Utf16BE);
        return decoder(raw.mid(2));
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString decoded = utf8(raw);
    if (!utf8.hasError()) {
        return decoded;
    }
    if (QTextCodec* gb = QTextCodec::codecForName("GB18030")) {
        return gb->toUnicode(raw);
    }
    return QString::fromLocal8Bit(raw);
}

bool readHtmlDocument(const QString& htmlPath, QTextDocument* document, QString* error)
{
    const QFileInfo inputInfo(htmlPath);
    if (!inputInfo.exists() || !inputInfo.isFile()) {
        if (error) *error = text("HTML 表格文件不存在：") + htmlPath;
        return false;
    }
    if (inputInfo.size() > htmltable::kMaximumHtmlBytes) {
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
    const QByteArray data = input.read(htmltable::kMaximumHtmlBytes + 1);
    if (data.size() > htmltable::kMaximumHtmlBytes) {
        if (error) {
            *error = text("HTML 表格文件超过 64 MiB 读取上限：") + htmlPath;
        }
        return false;
    }
    if (!input.atEnd()) {
        if (error) *error = text("读取 HTML 表格文件失败：") + htmlPath;
        return false;
    }
    document->setHtml(decodeHtml(data));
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
    QTextDocument document;
    if (!readHtmlDocument(htmlPath, &document, error)) {
        return QStringList();
    }
    const QVector<QTextTable*> tables = findTables(document.rootFrame());
    QStringList names;
    names.reserve(tables.size());
    for (int i = 0; i < tables.size(); ++i) {
        const QTextTable* table = tables.at(i);
        names.append(text("表格 %1 (%2 行 × %3 列)")
                         .arg(i + 1)
                         .arg(table->rows())
                         .arg(table->columns()));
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
    QTextDocument document;
    if (!readHtmlDocument(htmlPath, &document, error)) {
        return false;
    }
    const QVector<QTextTable*> tables = findTables(document.rootFrame());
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

    const QTextTable* table = tables.at(options.tableIndex);
    if (table->rows() <= 0 || table->columns() <= 0) {
        if (error) *error = text("HTML 表格没有可比较的行或列：") + htmlPath;
        return false;
    }
    const quint64 cellCount = static_cast<quint64>(table->rows())
        * static_cast<quint64>(table->columns());
    if (cellCount > kMaxCells) {
        if (error) {
            *error = text("HTML 表格超过 1000000 个单元格读取上限：") + htmlPath;
        }
        return false;
    }

    QByteArray converted;
    for (int row = 0; row < table->rows(); ++row) {
        if (row > 0) converted.append('\n');
        for (int column = 0; column < table->columns(); ++column) {
            if (column > 0) converted.append('\t');
            const QTextTableCell cell = table->cellAt(row, column);
            if (!cell.isValid()) {
                continue;
            }
            if (!options.expandMerged && (cell.row() != row || cell.column() != column)) {
                continue;
            }
            converted.append(encodedField(cellText(cell)));
        }
    }

    QSaveFile output(outputPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || output.write(converted) != converted.size()
        || !output.commit()) {
        if (error) *error = text("无法写入 HTML 表格转换临时文件：") + outputPath;
        return false;
    }
    return true;
}

} // namespace htmltable
