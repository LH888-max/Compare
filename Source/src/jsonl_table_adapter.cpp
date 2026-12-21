#include "jsonl_table_adapter.h"
#include "atomicdocumentwriter.h"
#include "structuredsemantic.h"
#include "tablecomparer.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QLocale>
#include <QStringList>

#include <charconv>
#include <cmath>

namespace {

constexpr qint64 kMaxLineBytes = 16ll * 1024ll * 1024ll;
constexpr int kChunkBytes = 256 * 1024;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

class BufferedLineReader {
public:
    explicit BufferedLineReader(QFile& file) : file_(file)
    {
        buf_.resize(kChunkBytes);
    }

    void reset()
    {
        pos_ = 0;
        len_ = 0;
        eof_ = false;
    }

    bool nextLine(QByteArray* out, bool* tooLong)
    {
        out->clear();
        *tooLong = false;
        bool sawAny = false;
        while (true) {
            if (pos_ >= len_) {
                if (eof_) {
                    break;
                }
                const qint64 n = file_.read(buf_.data(), kChunkBytes);
                if (n <= 0) {
                    eof_ = true;
                    break;
                }
                pos_ = 0;
                len_ = static_cast<int>(n);
            }
            const char* data = buf_.constData();
            int scan = pos_;
            while (scan < len_ && data[scan] != '\n') {
                ++scan;
            }
            const int run = scan - pos_;
            if (run > 0) {
                sawAny = true;
                if (out->size() + run > kMaxLineBytes) {
                    *tooLong = true;
                    return false;
                }
                out->append(data + pos_, run);
            }
            if (scan < len_) {
                sawAny = true;
                pos_ = scan + 1;
                break;
            }
            pos_ = len_;
        }
        if (out->endsWith('\r')) {
            out->chop(1);
        }
        return sawAny;
    }

private:
    QFile& file_;
    QByteArray buf_;
    int pos_ = 0;
    int len_ = 0;
    bool eof_ = false;
};

bool needsSemanticJsonParse(const QByteArray& line)
{
    int digits = 0;
    bool hasExp = false;
    const char* data = line.constData();
    const int size = line.size();
    for (int i = 0; i < size; ++i) {
        const unsigned char c = static_cast<unsigned char>(data[i]);
        if (c >= '0' && c <= '9') {
            if (++digits >= 16) return true;
        } else if (c == '.' && digits > 0) {
            continue;
        } else if ((c == 'e' || c == 'E') && digits > 0) {
            hasExp = true;
            if (digits >= 14) return true;
            digits = 0;
        } else {
            if (hasExp && digits >= 14) return true;
            digits = 0;
            hasExp = false;
        }
    }
    return false;
}

void appendJsonStringEscaped(const QString& s, QString* out)
{
    out->append(QLatin1Char('"'));
    for (const QChar ch : s) {
        const ushort u = ch.unicode();
        switch (u) {
        case '"': out->append(QLatin1String("\\\"")); break;
        case '\\': out->append(QLatin1String("\\\\")); break;
        case '\b': out->append(QLatin1String("\\b")); break;
        case '\f': out->append(QLatin1String("\\f")); break;
        case '\n': out->append(QLatin1String("\\n")); break;
        case '\r': out->append(QLatin1String("\\r")); break;
        case '\t': out->append(QLatin1String("\\t")); break;
        default:
            if (u < 0x20u) {
                out->append(QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0')));
            } else {
                out->append(ch);
            }
            break;
        }
    }
    out->append(QLatin1Char('"'));
}

void appendCompactSemanticJson(const semantic::Node& node, QString* out, int depth = 0)
{
    if (depth > 64 || out->size() > tablecompare::kMaxGridCellChars + 64) {
        out->append(QLatin1String("null"));
        return;
    }
    switch (node.kind) {
    case semantic::Node::Null:
        out->append(QLatin1String("null"));
        break;
    case semantic::Node::Bool:
        out->append(node.boolVal ? QLatin1String("true") : QLatin1String("false"));
        break;
    case semantic::Node::Number:
        out->append(node.textVal);
        break;
    case semantic::Node::String:
        appendJsonStringEscaped(node.textVal, out);
        break;
    case semantic::Node::Array:
        out->append(QLatin1Char('['));
        for (int i = 0; i < node.children.size(); ++i) {
            if (i > 0) out->append(QLatin1Char(','));
            appendCompactSemanticJson(node.children.at(i), out, depth + 1);
            if (out->size() > tablecompare::kMaxGridCellChars + 64) break;
        }
        out->append(QLatin1Char(']'));
        break;
    case semantic::Node::Object:
        out->append(QLatin1Char('{'));
        for (int i = 0; i < node.entries.size(); ++i) {
            if (i > 0) out->append(QLatin1Char(','));
            appendJsonStringEscaped(node.entries.at(i).first, out);
            out->append(QLatin1Char(':'));
            appendCompactSemanticJson(node.entries.at(i).second, out, depth + 1);
            if (out->size() > tablecompare::kMaxGridCellChars + 64) break;
        }
        out->append(QLatin1Char('}'));
        break;
    default:
        appendJsonStringEscaped(semantic::formatNodeSummary(node), out);
        break;
    }
}

QString formatJsonValue(const QJsonValue& value)
{
    switch (value.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return QString();
    case QJsonValue::Bool:
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QJsonValue::Double: {
        const double d = value.toDouble();
        if (std::isfinite(d) && std::trunc(d) == d
            && d >= -9007199254740992.0 && d <= 9007199254740992.0) {
            return QString::number(value.toInteger());
        }
        char buf[64];
        const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), d);
        if (ec == std::errc{}) {
            return QString::fromLatin1(buf, static_cast<qsizetype>(ptr - buf));
        }
        return QLocale::c().toString(d, 'g', 15);
    }
    case QJsonValue::String:
        return value.toString();
    case QJsonValue::Array:
        return QString::fromUtf8(
            QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));
    case QJsonValue::Object:
        return QString::fromUtf8(
            QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
    }
    return QString();
}

QString formatSemanticNode(const semantic::Node& node)
{
    switch (node.kind) {
    case semantic::Node::Null:
        return QString();
    case semantic::Node::Bool:
        return node.boolVal ? QStringLiteral("true") : QStringLiteral("false");
    case semantic::Node::Number:
    case semantic::Node::String:
        return node.textVal;
    default: {
        QString out;
        out.reserve(128);
        appendCompactSemanticJson(node, &out, 0);
        return out;
    }
    }
}

QString tsvField(const QString& value)
{
    QString clipped = value;
    if (clipped.size() > tablecompare::kMaxGridCellChars) {
        clipped = clipped.left(tablecompare::kMaxGridCellChars) + QChar(0x2026);
    }
    const bool quoted = clipped.contains(QLatin1Char('\t'))
        || clipped.contains(QLatin1Char('\r'))
        || clipped.contains(QLatin1Char('\n'))
        || clipped.contains(QLatin1Char('"'));
    if (!quoted) {
        return clipped;
    }
    clipped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + clipped + QLatin1Char('"');
}

void stripUtf8Bom(QByteArray* line)
{
    if (line->startsWith("\xEF\xBB\xBF")) {
        line->remove(0, 3);
    }
}

bool parseJsonLine(const QByteArray& rawLine,
                   quint64 lineNumber,
                   const QString& path,
                   QJsonDocument* doc,
                   QString* error)
{
    QJsonParseError parseError;
    *doc = QJsonDocument::fromJson(rawLine, &parseError);
    if (parseError.error != QJsonParseError::NoError || doc->isNull()) {
        if (error) {
            *error = text("无法解析 JSONL 第 %1 行（%2）：%3")
                .arg(lineNumber)
                .arg(QFileInfo(path).fileName(), parseError.errorString());
        }
        return false;
    }
    return true;
}

} // namespace

namespace jsonlcompare {

bool isJsonlPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("jsonl") || suffix == QLatin1String("ndjson");
}

bool convertToTsv(const QString& jsonlPath,
                  const QString& tsvPath,
                  QString* error,
                  CancelCallback shouldCancel)
{
    const QFileInfo info(jsonlPath);
    if (!info.isFile()) {
        if (error) *error = text("JSONL 文件不存在：") + jsonlPath;
        return false;
    }

    QFile in(jsonlPath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 JSONL 文件：") + jsonlPath;
        return false;
    }

    // Pass 1: discover union of column names in first-seen order (bounded memory).
    QStringList columns;
    QHash<QString, int> columnIndex;
    quint64 lineNumber = 0;
    bool firstLine = true;
    BufferedLineReader reader(in);
    QByteArray line;
    bool tooLong = false;
    while (reader.nextLine(&line, &tooLong)) {
        if ((lineNumber & 1023ull) == 0 && shouldCancel && shouldCancel()) {
            return false;
        }
        ++lineNumber;
        if (firstLine) {
            stripUtf8Bom(&line);
            firstLine = false;
        }
        const QByteArray trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;

        QJsonDocument doc;
        if (!parseJsonLine(trimmed, lineNumber, jsonlPath, &doc, error)) {
            return false;
        }
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                if (!columnIndex.contains(it.key())) {
                    if (columns.size() >= tablecompare::kMaxGridColumns) {
                        continue;
                    }
                    columnIndex.insert(it.key(), columns.size());
                    columns.append(it.key());
                }
            }
        } else {
            const QString key = QStringLiteral("value");
            if (!columnIndex.contains(key) && columns.size() < tablecompare::kMaxGridColumns) {
                columnIndex.insert(key, columns.size());
                columns.append(key);
            }
        }
    }
    if (tooLong) {
        if (error) {
            *error = text("JSONL 第 %1 行超过 16 MiB 单行上限。").arg(lineNumber + 1);
        }
        return false;
    }

    if (columns.isEmpty()) {
        return atomicwriter::writeBytes(tsvPath, QByteArray(), error);
    }

    // Pass 2: stream records into aligned UTF-8 TSV with chunked output buffering.
    if (!in.seek(0)) {
        if (error) *error = text("无法重新读取 JSONL 文件：") + jsonlPath;
        return false;
    }
    reader.reset();

    const int colCount = columns.size();
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        tsvPath,
        [&](QIODevice& out, QString* writerErr) -> bool {
            QByteArray chunk;
            chunk.reserve(kChunkBytes + 4096);
            const auto flushChunk = [&]() -> bool {
                if (chunk.isEmpty()) return true;
                const bool wrote = out.write(chunk) == chunk.size();
                chunk.clear();
                if (!wrote && writerErr) {
                    *writerErr = text("写入 JSONL 临时表格记录失败。");
                }
                return wrote;
            };

            for (int c = 0; c < colCount; ++c) {
                if (c > 0) chunk.append('\t');
                chunk.append(tsvField(columns.at(c)).toUtf8());
            }
            chunk.append('\n');

            quint64 passLine = 0;
            bool isFirst = true;
            bool passTooLong = false;
            QStringList rowValues;
            rowValues.resize(colCount);
            while (reader.nextLine(&line, &passTooLong)) {
                if ((passLine & 1023ull) == 0 && shouldCancel && shouldCancel()) {
                    return false;
                }
                ++passLine;
                if (isFirst) {
                    stripUtf8Bom(&line);
                    isFirst = false;
                }
                const QByteArray trimmed = line.trimmed();
                if (trimmed.isEmpty()) continue;

                for (int c = 0; c < colCount; ++c) rowValues[c].clear();

                // Preserve exact 64-bit / arbitrary-precision number lexemes via semantic JSON parser.
                bool usedSemantic = false;
                if (needsSemanticJsonParse(trimmed)) {
                    semantic::Document sdoc;
                    if (semantic::parseJsonDocument(QString::fromUtf8(trimmed), &sdoc) && sdoc.ok) {
                        usedSemantic = true;
                        if (sdoc.root.kind == semantic::Node::Object) {
                            for (const auto& kv : sdoc.root.entries) {
                                const int idx = columnIndex.value(kv.first, -1);
                                if (idx >= 0 && idx < colCount) {
                                    rowValues[idx] = formatSemanticNode(kv.second);
                                }
                            }
                        } else {
                            const int idx = columnIndex.value(QStringLiteral("value"), -1);
                            if (idx >= 0 && idx < colCount) {
                                rowValues[idx] = formatSemanticNode(sdoc.root);
                            }
                        }
                    }
                }

                if (!usedSemantic) {
                    QJsonDocument doc;
                    if (!parseJsonLine(trimmed, passLine, jsonlPath, &doc, writerErr)) {
                        return false;
                    }
                    if (doc.isObject()) {
                        const QJsonObject obj = doc.object();
                        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                            const int idx = columnIndex.value(it.key(), -1);
                            if (idx >= 0 && idx < colCount) {
                                rowValues[idx] = formatJsonValue(it.value());
                            }
                        }
                    } else {
                        const int idx = columnIndex.value(QStringLiteral("value"), -1);
                        if (idx >= 0 && idx < colCount) {
                            rowValues[idx] = doc.isArray()
                                ? QString::fromUtf8(QJsonDocument(doc.array()).toJson(QJsonDocument::Compact))
                                : QString::fromUtf8(trimmed);
                        }
                    }
                }

                for (int c = 0; c < colCount; ++c) {
                    if (c > 0) chunk.append('\t');
                    chunk.append(tsvField(rowValues.at(c)).toUtf8());
                }
                chunk.append('\n');
                if (chunk.size() >= kChunkBytes && !flushChunk()) {
                    return false;
                }
            }
            if (passTooLong) {
                if (writerErr) {
                    *writerErr = text("JSONL 第 %1 行超过 16 MiB 单行上限。").arg(passLine + 1);
                }
                return false;
            }
            return flushChunk();
        },
        nullptr,
        &writeErr);

    if (!ok && error && error->isEmpty() && !(shouldCancel && shouldCancel())) {
        *error = writeErr.isEmpty() ? text("转换 JSONL 表格失败。") : writeErr;
    }
    return ok;
}

} // namespace jsonlcompare
