#include "tablecomparer_internal.h"
#include "tablefixedwidth.h"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QStringDecoder>

#include <limits>

namespace tablecompare {
namespace detail {

namespace {

QString compactFieldPreview(const QByteArray& field)
{
    QString value = fieldText(field);
    value.replace(QLatin1Char('\n'), text("\\n"));
    value.replace(QLatin1Char('\r'), text("\\r"));
    const int maximumCharacters = 96;
    return value.size() > maximumCharacters
        ? value.left(maximumCharacters) + QChar(0x2026) : value;
}

QString compactGridCell(const QByteArray& field)
{
    QString value = fieldText(field);
    value.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    value.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return value.size() > tablecompare::kMaxGridCellChars
        ? value.left(tablecompare::kMaxGridCellChars) + QChar(0x2026) : value;
}

} // namespace

QString fieldText(const QByteArray& field)
{
    // The reader already consumed the file signature. U+FEFF inside a field is data.
    QStringDecoder decode(QStringDecoder::Utf8, QStringConverter::Flag::ConvertInitialBom
                                                | QStringConverter::Flag::Stateless);
    return decode(field);
}

QByteArray normalizedField(const QByteArray& field,
                           const TableCompareOptions& options)
{
    if (!options.ignoreWhitespace && !options.ignoreCase) {
        return field;
    }
    QString value = fieldText(field);
    if (options.ignoreWhitespace) {
        value = value.simplified();
    }
    if (options.ignoreCase) {
        value = value.toCaseFolded();
    }
    return value.toUtf8();
}

QString fieldsPreview(const QVector<QByteArray>& fields)
{
    QStringList values;
    for (int i = 0; i < fields.size(); ++i) {
        values.append(fieldText(fields.at(i)));
    }
    QString value = values.join(text(" | "));
    value.replace(QLatin1Char('\n'), text("\\n"));
    value.replace(QLatin1Char('\r'), text("\\r"));
    if (value.size() > 240) {
        value = value.left(240) + QChar(0x2026);
    }
    return value;
}

DelimitedRecordReader::DelimitedRecordReader(const QString& path,
                                             char delimiter,
                                             qint64 maxRecordBytes,
                                             CancelCallback shouldCancel,
                                             const QVector<int>& fixedWidths)
    : file_(path),
      delimiter_(delimiter),
      fixedWidths_(fixedWidths),
      maxRecordBytes_(maxRecordBytes),
      shouldCancel_(shouldCancel),
      encoding_(textcodec::Encoding::Utf8),
      bufferPosition_(0),
      bytesConsumed_(0),
      recordNumber_(0),
      failed_(false),
      canceled_(false),
      eof_(false)
{
}

bool DelimitedRecordReader::open()
{
    eof_ = false;
    if (!file_.open(QIODevice::ReadOnly)) {
        error_ = text("无法打开表格文件：") + file_.fileName();
        failed_ = true;
        return false;
    }
    QByteArray probe = file_.peek(65536);
    bool hasBom = false;
    if (!textcodec::detectEncoding(probe, &encoding_, &hasBom, true)) {
        encoding_ = textcodec::Encoding::Utf8;
        hasBom = false;
    } else if (encoding_ == textcodec::Encoding::Utf8 && !hasBom) {
        bool allAscii = true;
        for (char ch : probe) {
            if (static_cast<unsigned char>(ch) >= 0x80u) {
                allAscii = false;
                break;
            }
        }
        if (allAscii && file_.size() > probe.size()) {
            const qint64 scanLen = qMin<qint64>(file_.size(), 4ll * 1024ll * 1024ll);
            const QByteArray deeper = file_.peek(scanLen);
            textcodec::Encoding deepEnc = textcodec::Encoding::Utf8;
            bool deepBom = false;
            if (textcodec::detectEncoding(deeper, &deepEnc, &deepBom, true)) {
                encoding_ = deepEnc;
                hasBom = deepBom;
            }
        }
    }
    if (hasBom) {
        const int bom = textcodec::bomLength(probe, encoding_);
        if (bom > 0) {
            if (!file_.seek(bom)) {
                error_ = text("无法读取表格文件的编码签名：") + file_.fileName();
                failed_ = true;
                return false;
            }
            bytesConsumed_ = static_cast<quint64>(bom);
        }
    }
    if (fixedWidths_.isEmpty() && delimiter_ == '\0') {
        fixedWidths_ = detectFixedWidthColumns(file_.fileName());
    }
    return true;
}

bool DelimitedRecordReader::read(QVector<QByteArray>* fields, quint64* rowNumber, quint64* offset)
{
    fields->clear();
    const quint64 startOffset = bytesConsumed_;

    // Fixed-width mode: read one physical line using fast buffer scanning and split by character widths.
    if (!fixedWidths_.isEmpty() || delimiter_ == '\0') {
        QByteArray line;
        bool sawAny = false;
        while (true) {
            if (bufferPosition_ >= buffer_.size()) {
                if (shouldCancel_ && shouldCancel_()) {
                    canceled_ = true;
                    return false;
                }
                if (!refill()) {
                    if (failed_ || canceled_) return false;
                    if (!sawAny) return false;
                    break;
                }
            }
            const char* data = buffer_.constData();
            const int bufSize = buffer_.size();
            int pos = bufferPosition_;
            while (pos < bufSize && data[pos] != '\n' && data[pos] != '\r') {
                ++pos;
            }
            const int runLen = pos - bufferPosition_;
            if (runLen > 0) {
                sawAny = true;
                if (bytesConsumed_ - startOffset + static_cast<quint64>(runLen)
                    > static_cast<quint64>(maxRecordBytes_)) {
                    error_ = text("单条表格记录超过配置上限：") + file_.fileName();
                    failed_ = true;
                    return false;
                }
                line.append(data + bufferPosition_, runLen);
                bufferPosition_ = pos;
                bytesConsumed_ += static_cast<quint64>(runLen);
            }
            if (bufferPosition_ < bufSize) {
                sawAny = true;
                const char eol = data[bufferPosition_++];
                ++bytesConsumed_;
                if (eol == '\r') {
                    char next = 0;
                    if (peek(&next) && next == '\n') {
                        take(&next);
                    }
                }
                break;
            }
        }
        *fields = fixedWidths_.isEmpty()
            ? QVector<QByteArray>{line}
            : splitFixedWidthLine(line, fixedWidths_, true);
        ++recordNumber_;
        *rowNumber = recordNumber_;
        *offset = startOffset;
        return true;
    }

    QByteArray field;
    bool sawAny = false;
    bool inQuotes = false;
    bool fieldStarted = false;
    bool quoteClosed = false;
    QByteArray trailingWs;
    while (true) {
        if (bufferPosition_ >= buffer_.size()) {
            if (shouldCancel_ && shouldCancel_()) {
                canceled_ = true;
                return false;
            }
            if (!refill()) {
                if (failed_ || canceled_) {
                    return false;
                }
                if (!sawAny && fields->isEmpty() && field.isEmpty() && !fieldStarted) {
                    return false;
                }
                fields->append(field);
                break;
            }
        }

        // Fast-path block scan (64 KiB chunks so long records stay cancel-responsive).
        const char* data = buffer_.constData();
        const int bufSize = buffer_.size();
        const int scanLimit = qMin(bufSize, bufferPosition_ + 65536);
        if (!inQuotes && !quoteClosed) {
            const int startPos = bufferPosition_;
            int pos = startPos;
            if (!fieldStarted && pos < bufSize && data[pos] == '"') {
                // Fall through to single-byte quote opener below.
            } else {
                const char delim = delimiter_;
                while (pos < scanLimit) {
                    const char c = data[pos];
                    if (c == delim || c == '\n' || c == '\r') {
                        break;
                    }
                    ++pos;
                }
                const int runLen = pos - startPos;
                if (runLen > 0) {
                    sawAny = true;
                    if (bytesConsumed_ - startOffset + static_cast<quint64>(runLen)
                        > static_cast<quint64>(maxRecordBytes_)) {
                        error_ = text("单条表格记录超过配置上限：") + file_.fileName();
                        failed_ = true;
                        return false;
                    }
                    field.append(data + startPos, runLen);
                    bufferPosition_ = pos;
                    bytesConsumed_ += static_cast<quint64>(runLen);
                    fieldStarted = true;
                    if (bufferPosition_ >= scanLimit) {
                        if (shouldCancel_ && shouldCancel_()) {
                            canceled_ = true;
                            return false;
                        }
                        continue;
                    }
                }
            }
        } else if (inQuotes) {
            const int startPos = bufferPosition_;
            int pos = startPos;
            while (pos < scanLimit && data[pos] != '"') {
                ++pos;
            }
            const int runLen = pos - startPos;
            if (runLen > 0) {
                sawAny = true;
                if (bytesConsumed_ - startOffset + static_cast<quint64>(runLen)
                    > static_cast<quint64>(maxRecordBytes_)) {
                    error_ = text("单条表格记录超过配置上限：") + file_.fileName();
                    failed_ = true;
                    return false;
                }
                field.append(data + startPos, runLen);
                bufferPosition_ = pos;
                bytesConsumed_ += static_cast<quint64>(runLen);
                if (bufferPosition_ >= scanLimit) {
                    if (shouldCancel_ && shouldCancel_()) {
                        canceled_ = true;
                        return false;
                    }
                    continue;
                }
            }
        }

        const char value = data[bufferPosition_++];
        ++bytesConsumed_;
        sawAny = true;
        if (bytesConsumed_ - startOffset > static_cast<quint64>(maxRecordBytes_)) {
            error_ = text("单条表格记录超过配置上限：") + file_.fileName();
            failed_ = true;
            return false;
        }

        if (inQuotes) {
            if (value == '"') {
                char next = 0;
                if (peek(&next) && next == '"') {
                    take(&next);
                    field.append('"');
                } else {
                    inQuotes = false;
                    quoteClosed = true;
                }
            } else {
                field.append(value);
            }
            continue;
        }
        if (quoteClosed
            && value != delimiter_ && value != '\r' && value != '\n') {
            if (value == ' ' || value == '\t') {
                trailingWs.append(value);
                continue;
            }
            field.append(trailingWs);
            trailingWs.clear();
            field.append(value);
            quoteClosed = false;
            continue;
        }
        if (value == delimiter_) {
            fields->append(field);
            field.clear();
            trailingWs.clear();
            fieldStarted = false;
            quoteClosed = false;
        } else if (value == '\n' || value == '\r') {
            if (value == '\r') {
                char next = 0;
                if (peek(&next) && next == '\n') {
                    take(&next);
                }
            }
            fields->append(field);
            break;
        } else if (value == '"' && !fieldStarted && field.isEmpty()) {
            inQuotes = true;
            fieldStarted = true;
        } else {
            field.append(value);
            fieldStarted = true;
        }
    }
    ++recordNumber_;
    *rowNumber = recordNumber_;
    *offset = startOffset;
    return true;
}

quint64 DelimitedRecordReader::bytesRead() const
{
    if (encoding_ == textcodec::Encoding::Utf16Le
        || encoding_ == textcodec::Encoding::Utf16Be
        || encoding_ == textcodec::Encoding::Gb18030) {
        if (file_.atEnd() && bufferPosition_ >= buffer_.size()) {
            return static_cast<quint64>(file_.pos());
        }
        return qMin<quint64>(static_cast<quint64>(file_.pos()), bytesConsumed_);
    }
    return bytesConsumed_;
}

bool DelimitedRecordReader::refill()
{
    if (eof_ || failed_ || canceled_) {
        buffer_.clear();
        bufferPosition_ = 0;
        return false;
    }
    if (encoding_ == textcodec::Encoding::Utf16Le
        || encoding_ == textcodec::Encoding::Utf16Be) {
        QByteArray raw = pendingUtf16_ + file_.read(1024 * 1024);
        pendingUtf16_.clear();
        if (!raw.isEmpty() && (raw.size() % 2) != 0 && !file_.atEnd()) {
            pendingUtf16_ = raw.right(1);
            raw.chop(1);
        }
        buffer_ = raw.isEmpty()
            ? QByteArray()
            : textcodec::decodeLine(raw, encoding_).toUtf8();
    } else if (encoding_ == textcodec::Encoding::Gb18030) {
        QByteArray raw = pendingGb18030_ + file_.read(1024 * 1024);
        pendingGb18030_.clear();
        if (!raw.isEmpty() && !file_.atEnd()) {
            const int lastNl = raw.lastIndexOf('\n');
            if (lastNl >= 0 && lastNl + 1 < raw.size()) {
                pendingGb18030_ = raw.mid(lastNl + 1);
                raw.truncate(lastNl + 1);
            } else if (lastNl < 0 && raw.size() > 4) {
                int cut = 0;
                const int n = raw.size();
                while (cut < n) {
                    const unsigned char b0 = static_cast<unsigned char>(raw.at(cut));
                    if (b0 < 0x80u) {
                        ++cut;
                    } else if (b0 >= 0x81u && b0 <= 0xFEu) {
                        if (cut + 1 >= n) break;
                        const unsigned char b1 = static_cast<unsigned char>(raw.at(cut + 1));
                        if (b1 >= 0x40u && b1 <= 0xFEu && b1 != 0x7Fu) {
                            cut += 2;
                        } else if (b1 >= 0x30u && b1 <= 0x39u) {
                            if (cut + 3 >= n) break;
                            cut += 4;
                        } else {
                            ++cut;
                        }
                    } else {
                        ++cut;
                    }
                }
                if (cut > 0 && cut < n) {
                    pendingGb18030_ = raw.mid(cut);
                    raw.truncate(cut);
                }
            }
        }
        buffer_ = raw.isEmpty()
            ? QByteArray()
            : textcodec::decodeLine(raw, encoding_).toUtf8();
    } else {
        constexpr qint64 kReadChunkBytes = 4 * 1024 * 1024;
        if (buffer_.capacity() < kReadChunkBytes) {
            buffer_.reserve(kReadChunkBytes);
        }
        buffer_.resize(kReadChunkBytes);
        const qint64 n = file_.read(buffer_.data(), kReadChunkBytes);
        if (n < 0) {
            buffer_.clear();
            bufferPosition_ = 0;
            error_ = text("读取表格文件失败：") + file_.fileName();
            failed_ = true;
            return false;
        }
        buffer_.resize(static_cast<qsizetype>(n));
    }
    bufferPosition_ = 0;
    if (!buffer_.isEmpty()) {
        return true;
    }
    if (file_.atEnd()) {
        eof_ = true;
    } else {
        error_ = text("读取表格文件失败：") + file_.fileName();
        failed_ = true;
    }
    return false;
}

bool DelimitedRecordReader::peek(char* value)
{
    if (bufferPosition_ >= buffer_.size() && !refill()) {
        return false;
    }
    *value = buffer_.at(bufferPosition_);
    return true;
}

bool DelimitedRecordReader::take(char* value)
{
    if (!peek(value)) {
        return false;
    }
    ++bufferPosition_;
    ++bytesConsumed_;
    return true;
}

void captureGridCells(const TableRecord* left,
                      const TableRecord* right,
                      TableDifference* row)
{
    const int maxGridCols = tablecompare::kMaxGridColumns;
    if (left) {
        const int count = qMin(left->fields.size(), maxGridCols);
        row->gridCellsA.reserve(count);
        for (int i = 0; i < count; ++i) {
            row->gridCellsA.append(compactGridCell(left->fields.at(i)));
        }
    }
    if (right) {
        const int count = qMin(right->fields.size(), maxGridCols);
        row->gridCellsB.reserve(count);
        for (int i = 0; i < count; ++i) {
            row->gridCellsB.append(compactGridCell(right->fields.at(i)));
        }
    }
}

void captureFieldPreviews(const TableRecord* left,
                          const TableRecord* right,
                          TableDifference* difference)
{
    difference->fieldCountA = left ? left->fields.size() : 0;
    difference->fieldCountB = right ? right->fields.size() : 0;
    const int maximumColumns = 8;
    const int fieldCount = qMax(difference->fieldCountA, difference->fieldCountB);
    for (int column = 0; column < qMin(3, fieldCount); ++column) {
        difference->fieldPreviewColumns.append(column);
    }
    for (int column : difference->changedColumns) {
        if (difference->fieldPreviewColumns.size() >= maximumColumns) break;
        if (!difference->fieldPreviewColumns.contains(column)) {
            difference->fieldPreviewColumns.append(column);
        }
    }
    for (int column : difference->fieldPreviewColumns) {
        difference->fieldPreviewsA.append(left && column < left->fields.size()
            ? compactFieldPreview(left->fields.at(column)) : QString());
        difference->fieldPreviewsB.append(right && column < right->fields.size()
            ? compactFieldPreview(right->fields.at(column)) : QString());
    }
    captureGridCells(left, right, difference);
}

bool readRecord(DelimitedRecordReader* reader,
                const TableCompareOptions& options,
                const QVector<int>& columnOrder,
                const QVector<int>& keyColumns,
                TableRecord* record,
                QString* error)
{
    QVector<QByteArray> rawFields;
    if (!reader->read(&rawFields, &record->rowNumber, &record->offset)) {
        return false;
    }
    record->preview = fieldsPreview(rawFields);
    record->fields.clear();
    record->fields.reserve(rawFields.size());
    for (int i = 0; i < rawFields.size(); ++i) {
        record->fields.append(normalizedField(rawFields.at(i), options));
    }
    if (!columnOrder.isEmpty()) {
        QVector<QByteArray> reordered;
        reordered.reserve(qMax(record->fields.size(), columnOrder.size()));
        for (int i = 0; i < columnOrder.size(); ++i) {
            const int source = columnOrder.at(i);
            reordered.append(source >= 0 && source < record->fields.size()
                                 ? record->fields.at(source)
                                 : QByteArray());
        }
        for (int i = columnOrder.size(); i < record->fields.size(); ++i) {
            reordered.append(record->fields.at(i));
        }
        record->fields = reordered;
    }
    if (!keyColumns.isEmpty()) {
        QVector<QByteArray> keyFields;
        keyFields.reserve(keyColumns.size());
        for (int i = 0; i < keyColumns.size(); ++i) {
            const int column = keyColumns.at(i);
            if (column >= record->fields.size()) {
                *error = text("关键列超出第 %1 行的列数。").arg(record->rowNumber);
                return false;
            }
            const QByteArray& field = record->fields.at(column);
            keyFields.append(field);
            const QByteArray sortKey = sortField(field, column, options);
            record->matchKey.append(QByteArray::number(sortKey.size()));
            record->matchKey.append(':');
            record->matchKey.append(sortKey);
        }
        record->key = fieldsPreview(keyFields);
    } else {
        record->key = QString::number(record->rowNumber);
        record->matchKey = QByteArray::number(record->rowNumber);
    }
    return true;
}

void fillBuffer(QVector<TableRecord>* buffer,
                DelimitedRecordReader* reader,
                const TableCompareOptions& options,
                const QVector<int>& columnOrder,
                const QVector<int>& keyColumns,
                int targetSize,
                QString* error)
{
    while (buffer->size() < targetSize && !reader->atEnd()) {
        TableRecord record;
        if (!readRecord(reader, options, columnOrder, keyColumns, &record, error)) {
            break;
        }
        buffer->append(record);
    }
}

bool isIgnoredColumn(int column, const TableCompareOptions& options)
{
    return options.ignoredColumns.contains(column);
}

bool isUnimportantColumn(int column, const TableCompareOptions& options)
{
    return !options.ignoredColumns.contains(column)
        && options.unimportantColumns.contains(column);
}

bool isMinorDifference(const QVector<int>& changedCols, const TableCompareOptions& options)
{
    if (changedCols.isEmpty() || options.unimportantColumns.isEmpty()) {
        return false;
    }
    for (int col : changedCols) {
        if (!isUnimportantColumn(col, options)) {
            return false;
        }
    }
    return true;
}

bool fieldsEqual(const QVector<QByteArray>& left,
                 const QVector<QByteArray>& right,
                 const TableCompareOptions& options)
{
    const int count = qMax(left.size(), right.size());
    for (int i = 0; i < count; ++i) {
        if (isIgnoredColumn(i, options)) {
            continue;
        }
        if (i >= left.size() || i >= right.size()
            || !fieldsEquivalent(left.at(i), right.at(i), i, options)) {
            return false;
        }
    }
    return true;
}

QVector<int> changedColumns(const QVector<QByteArray>& left,
                            const QVector<QByteArray>& right,
                            const TableCompareOptions& options)
{
    QVector<int> columns;
    const int count = qMax(left.size(), right.size());
    for (int i = 0; i < count; ++i) {
        if (isIgnoredColumn(i, options)) {
            continue;
        }
        if (i >= left.size() || i >= right.size()
            || !fieldsEquivalent(left.at(i), right.at(i), i, options)) {
            columns.append(i);
        }
    }
    return columns;
}

bool findResync(const QVector<TableRecord>& left,
                const QVector<TableRecord>& right,
                int* leftIndex,
                int* rightIndex)
{
    int bestScore = (std::numeric_limits<int>::max)();
    *leftIndex = -1;
    *rightIndex = -1;
    for (int i = 0; i < left.size(); ++i) {
        for (int j = 0; j < right.size(); ++j) {
            if (i == 0 && j == 0) {
                continue;
            }
            if (left.at(i).matchKey != right.at(j).matchKey) {
                continue;
            }
            const int score = i + j;
            if (score < bestScore) {
                bestScore = score;
                *leftIndex = i;
                *rightIndex = j;
            }
        }
    }
    return *leftIndex >= 0;
}

bool findKeyResync(const QVector<TableRecord>& left,
                   const QVector<TableRecord>& right,
                   const QVector<int>& keyColumns,
                   const TableCompareOptions& options,
                   int* leftIndex,
                   int* rightIndex)
{
    int bestScore = (std::numeric_limits<int>::max)();
    *leftIndex = -1;
    *rightIndex = -1;
    for (int i = 0; i < left.size(); ++i) {
        for (int j = 0; j < right.size(); ++j) {
            if (i == 0 && j == 0) {
                continue;
            }
            if (!keysEquivalent(left.at(i), right.at(j), keyColumns, options)) {
                continue;
            }
            const int score = i + j;
            if (score < bestScore) {
                bestScore = score;
                *leftIndex = i;
                *rightIndex = j;
            }
        }
    }
    return *leftIndex >= 0;
}

QStringList decodedFields(const QVector<QByteArray>& fields)
{
    QStringList values;
    for (int i = 0; i < fields.size(); ++i) {
        values.append(fieldText(fields.at(i)));
    }
    return values;
}

QVector<int> effectiveKeyColumns(const TableCompareOptions& options)
{
    QVector<int> columns;
    if (options.keyColumn >= 0) {
        columns.append(options.keyColumn);
    }
    columns += options.keyColumns;
    return columns;
}

bool buildColumnOrder(const QVector<QByteArray>& left,
                      const QVector<QByteArray>& right,
                      const TableCompareOptions& options,
                      QVector<int>* rightColumnOrder,
                      bool* sameColumns,
                      QString* error)
{
    rightColumnOrder->clear();
    *sameColumns = false;
    QHash<QByteArray, int> rightIndexes;
    QSet<QByteArray> leftNames;
    for (int i = 0; i < right.size(); ++i) {
        if (rightIndexes.contains(right.at(i))) {
            *error = text("按表头对齐时右侧表头包含重复列名。");
            return false;
        }
        rightIndexes.insert(right.at(i), i);
    }
    for (int i = 0; i < left.size(); ++i) {
        if (leftNames.contains(left.at(i))) {
            *error = text("按表头对齐时左侧表头包含重复列名。");
            return false;
        }
        leftNames.insert(left.at(i));
    }
    QHash<QString, QString> foldedMap;
    for (auto it = options.columnNameMapping.constBegin();
         it != options.columnNameMapping.constEnd(); ++it) {
        foldedMap.insert(it.key().trimmed().toCaseFolded(), it.value().trimmed());
    }
    QHash<QString, int> rightFoldedIndexes;
    for (int i = 0; i < right.size(); ++i) {
        rightFoldedIndexes.insert(fieldText(right.at(i)).trimmed().toCaseFolded(), i);
    }

    QSet<int> usedRightColumns;
    int matchedCount = 0;
    bool allLeftMatched = true;
    for (int i = 0; i < left.size(); ++i) {
        if (isIgnoredColumn(i, options)) {
            rightColumnOrder->append(-1);
            continue;
        }
        int rightIndex = -1;
        if (rightIndexes.contains(left.at(i))) {
            rightIndex = rightIndexes.value(left.at(i));
        } else if (!foldedMap.isEmpty()) {
            const QString leftKey = fieldText(left.at(i)).trimmed().toCaseFolded();
            if (foldedMap.contains(leftKey)) {
                const QString mappedRight = foldedMap.value(leftKey).toCaseFolded();
                if (rightFoldedIndexes.contains(mappedRight)) {
                    rightIndex = rightFoldedIndexes.value(mappedRight);
                }
            }
        }
        if (rightIndex < 0 || usedRightColumns.contains(rightIndex)) {
            rightColumnOrder->append(-1);
            allLeftMatched = false;
            continue;
        }
        rightColumnOrder->append(rightIndex);
        usedRightColumns.insert(rightIndex);
        ++matchedCount;
    }
    if (matchedCount == 0) {
        rightColumnOrder->clear();
        return true;
    }
    QVector<int> unusedRightColumns;
    for (int i = 0; i < right.size(); ++i) {
        if (!usedRightColumns.contains(i)) {
            unusedRightColumns.append(i);
        }
    }
    int unusedIndex = 0;
    for (int i = 0; i < rightColumnOrder->size() && unusedIndex < unusedRightColumns.size(); ++i) {
        if (rightColumnOrder->at(i) < 0 && isIgnoredColumn(i, options)) {
            (*rightColumnOrder)[i] = unusedRightColumns.at(unusedIndex++);
        }
    }
    while (unusedIndex < unusedRightColumns.size()) {
        rightColumnOrder->append(unusedRightColumns.at(unusedIndex++));
    }
    *sameColumns = (left.size() == right.size()) && allLeftMatched;
    return true;
}

} // namespace detail
} // namespace tablecompare
