#include "jsonl_table_adapter.h"
#include "atomicdocumentwriter.h"
#include "tablecomparer.h"

#include "yyjson.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QStringList>

#include <cstdlib>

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

struct ScopedYyjsonDoc {
    yyjson_doc* doc = nullptr;
    ~ScopedYyjsonDoc() { if (doc) yyjson_doc_free(doc); }
};

QString formatYyjsonValue(yyjson_val* val)
{
    if (!val) return QString();
    switch (yyjson_get_type(val)) {
    case YYJSON_TYPE_NULL:
        return QString();
    case YYJSON_TYPE_BOOL:
        return yyjson_get_bool(val) ? QStringLiteral("true") : QStringLiteral("false");
    case YYJSON_TYPE_RAW:
        return QString::fromUtf8(yyjson_get_raw(val),
                                 static_cast<qsizetype>(yyjson_get_len(val)));
    case YYJSON_TYPE_NUM:
        if (yyjson_is_sint(val)) {
            return QString::number(static_cast<qint64>(yyjson_get_sint(val)));
        }
        if (yyjson_is_uint(val)) {
            return QString::number(static_cast<quint64>(yyjson_get_uint(val)));
        }
        return QString::number(yyjson_get_real(val), 'g', 17);
    case YYJSON_TYPE_STR:
        return QString::fromUtf8(yyjson_get_str(val),
                                 static_cast<qsizetype>(yyjson_get_len(val)));
    case YYJSON_TYPE_ARR:
    case YYJSON_TYPE_OBJ: {
        size_t outLen = 0;
        char* json = yyjson_val_write_opts(val, YYJSON_WRITE_NOFLAG, nullptr, &outLen, nullptr);
        if (!json) return QString();
        const QString s = QString::fromUtf8(json, static_cast<qsizetype>(outLen));
        std::free(json);
        return s;
    }
    default:
        return QString();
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
                   ScopedYyjsonDoc* docOut,
                   QString* error)
{
    yyjson_read_err err{};
    docOut->doc = yyjson_read_opts(const_cast<char*>(rawLine.constData()),
                                   static_cast<size_t>(rawLine.size()),
                                   YYJSON_READ_NUMBER_AS_RAW,
                                   nullptr,
                                   &err);
    if (!docOut->doc || !yyjson_doc_get_root(docOut->doc)) {
        if (error) {
            *error = text("无法解析 JSONL 第 %1 行（%2）：%3")
                .arg(lineNumber)
                .arg(QFileInfo(path).fileName(),
                     QString::fromUtf8(err.msg ? err.msg : "syntax error"));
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

        ScopedYyjsonDoc doc;
        if (!parseJsonLine(trimmed, lineNumber, jsonlPath, &doc, error)) {
            return false;
        }
        yyjson_val* root = yyjson_doc_get_root(doc.doc);
        if (yyjson_is_obj(root)) {
            size_t idx = 0, max = 0;
            yyjson_val* k = nullptr;
            yyjson_val* v = nullptr;
            yyjson_obj_foreach(root, idx, max, k, v) {
                const QString key = QString::fromUtf8(yyjson_get_str(k),
                                                      static_cast<qsizetype>(yyjson_get_len(k)));
                if (!columnIndex.contains(key)) {
                    if (columns.size() >= tablecompare::kMaxGridColumns) {
                        continue;
                    }
                    columnIndex.insert(key, columns.size());
                    columns.append(key);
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

                ScopedYyjsonDoc doc;
                if (!parseJsonLine(trimmed, passLine, jsonlPath, &doc, writerErr)) {
                    return false;
                }
                yyjson_val* root = yyjson_doc_get_root(doc.doc);
                if (yyjson_is_obj(root)) {
                    size_t idx = 0, max = 0;
                    yyjson_val* k = nullptr;
                    yyjson_val* v = nullptr;
                    yyjson_obj_foreach(root, idx, max, k, v) {
                        const QString key = QString::fromUtf8(yyjson_get_str(k),
                                                              static_cast<qsizetype>(yyjson_get_len(k)));
                        const int colIdx = columnIndex.value(key, -1);
                        if (colIdx >= 0 && colIdx < colCount) {
                            rowValues[colIdx] = formatYyjsonValue(v);
                        }
                    }
                } else {
                    const int colIdx = columnIndex.value(QStringLiteral("value"), -1);
                    if (colIdx >= 0 && colIdx < colCount) {
                        rowValues[colIdx] = formatYyjsonValue(root);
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
