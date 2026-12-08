#include "tablecomparer.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QDateTime>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>
#include <QTemporaryDir>

#include <limits>
#include <functional>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString fieldText(const QByteArray& field)
{
    // The reader already consumed the file signature. U+FEFF inside a field is data.
    QStringDecoder decode(QStringDecoder::Utf8, QStringConverter::Flag::ConvertInitialBom
                                                | QStringConverter::Flag::Stateless);
    return decode(field);
}

QByteArray normalizedField(const QByteArray& field,
                           const tablecompare::TableCompareOptions& options)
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

class DelimitedRecordReader {
public:
    DelimitedRecordReader(const QString& path,
                          char delimiter,
                          qint64 maxRecordBytes,
                          tablecompare::CancelCallback shouldCancel)
        : file_(path),
          delimiter_(delimiter),
          maxRecordBytes_(maxRecordBytes),
          shouldCancel_(shouldCancel),
          encoding_(textcodec::Encoding::Utf8),
          bufferPosition_(0),
          bytesConsumed_(0),
          recordNumber_(0),
          failed_(false),
          canceled_(false)
    {
    }

    bool open()
    {
        if (!file_.open(QIODevice::ReadOnly)) {
            error_ = text("无法打开表格文件：") + file_.fileName();
            failed_ = true;
            return false;
        }
        const QByteArray probe = file_.peek(65536);
        bool hasBom = false;
        if (!textcodec::detectEncoding(probe, &encoding_, &hasBom, true)) {
            encoding_ = textcodec::Encoding::Utf8;
            hasBom = false;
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
        return true;
    }

    bool read(QVector<QByteArray>* fields, quint64* rowNumber, quint64* offset)
    {
        fields->clear();
        QByteArray field;
        const quint64 startOffset = bytesConsumed_;
        bool sawAny = false;
        bool inQuotes = false;
        bool fieldStarted = false;
        bool quoteClosed = false;
        while (true) {
            if ((bytesConsumed_ - startOffset) % 65536ull == 0
                && shouldCancel_ && shouldCancel_()) {
                canceled_ = true;
                return false;
            }
            char value = 0;
            if (!take(&value)) {
                if (failed_ || canceled_) {
                    return false;
                }
                if (inQuotes) {
                    error_ = text("表格文件包含未闭合的引号字段：") + file_.fileName();
                    failed_ = true;
                    return false;
                }
                if (!sawAny && fields->isEmpty() && field.isEmpty() && !fieldStarted) {
                    return false;
                }
                fields->append(field);
                break;
            }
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
                    continue;
                }
                error_ = text("引号字段闭合后存在无效字符：") + file_.fileName();
                failed_ = true;
                return false;
            }
            if (value == delimiter_) {
                fields->append(field);
                field.clear();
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

    quint64 bytesRead() const
    {
        if (encoding_ == textcodec::Encoding::Utf16Le
            || encoding_ == textcodec::Encoding::Utf16Be
            || encoding_ == textcodec::Encoding::Gb18030) {
            return static_cast<quint64>(file_.pos());
        }
        return bytesConsumed_;
    }
    bool failed() const { return failed_; }
    bool canceled() const { return canceled_; }
    QString error() const { return error_; }

private:
    bool refill()
    {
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
                }
            }
            buffer_ = raw.isEmpty()
                ? QByteArray()
                : textcodec::decodeLine(raw, encoding_).toUtf8();
        } else {
            buffer_ = file_.read(1024 * 1024);
        }
        bufferPosition_ = 0;
        if (!buffer_.isEmpty()) {
            return true;
        }
        if (!file_.atEnd()) {
            error_ = text("读取表格文件失败：") + file_.fileName();
            failed_ = true;
        }
        return false;
    }

    bool peek(char* value)
    {
        if (bufferPosition_ >= buffer_.size() && !refill()) {
            return false;
        }
        *value = buffer_.at(bufferPosition_);
        return true;
    }

    bool take(char* value)
    {
        if (!peek(value)) {
            return false;
        }
        ++bufferPosition_;
        ++bytesConsumed_;
        return true;
    }

    QFile file_;
    char delimiter_;
    qint64 maxRecordBytes_;
    tablecompare::CancelCallback shouldCancel_;
    textcodec::Encoding encoding_;
    QByteArray pendingUtf16_;
    QByteArray pendingGb18030_;
    QByteArray buffer_;
    int bufferPosition_;
    quint64 bytesConsumed_;
    quint64 recordNumber_;
    bool failed_;
    bool canceled_;
    QString error_;
};

struct TableRecord {
    quint64 rowNumber;
    quint64 offset;
    QVector<QByteArray> fields;
    QByteArray matchKey;
    QString key;
    QString preview;
};

QString compactFieldPreview(const QByteArray& field)
{
    QString value = fieldText(field);
    value.replace(QLatin1Char('\n'), text("\\n"));
    value.replace(QLatin1Char('\r'), text("\\r"));
    const int maximumCharacters = 96;
    return value.size() > maximumCharacters
        ? value.left(maximumCharacters) + QChar(0x2026) : value;
}

void captureFieldPreviews(const TableRecord* left,
                          const TableRecord* right,
                          tablecompare::TableDifference* difference)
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
}

bool readRecord(DelimitedRecordReader* reader,
                const tablecompare::TableCompareOptions& options,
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
            record->matchKey.append(QByteArray::number(field.size()));
            record->matchKey.append(':');
            record->matchKey.append(field);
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
                const tablecompare::TableCompareOptions& options,
                const QVector<int>& columnOrder,
                const QVector<int>& keyColumns,
                int targetSize,
                QString* error)
{
    while (buffer->size() < targetSize) {
        TableRecord record;
        if (!readRecord(reader, options, columnOrder, keyColumns, &record, error)) {
            break;
        }
        buffer->append(record);
    }
}

bool isIgnoredColumn(int column,
                     const tablecompare::TableCompareOptions& options)
{
    return options.ignoredColumns.contains(column);
}

bool fieldsEquivalent(const QByteArray& left,
                      const QByteArray& right,
                      int column,
                      const tablecompare::TableCompareOptions& options)
{
    if (isIgnoredColumn(column, options) || left == right) {
        return true;
    }
    const auto ruleIt = options.columnRules.constFind(column);
    const tablecompare::ColumnDataType colType = (ruleIt != options.columnRules.constEnd())
        ? ruleIt.value().type
        : tablecompare::ColumnDataType::Auto;
    if (colType == tablecompare::ColumnDataType::Text) {
        return false;
    }
    const double effNumTol = (ruleIt != options.columnRules.constEnd() && ruleIt.value().numericTolerance >= 0.0)
        ? ruleIt.value().numericTolerance
        : options.numericTolerance;
    const qint64 effDtTol = (ruleIt != options.columnRules.constEnd() && ruleIt.value().dateTimeToleranceSeconds >= 0)
        ? ruleIt.value().dateTimeToleranceSeconds
        : options.dateTimeToleranceSeconds;

    if (colType == tablecompare::ColumnDataType::Number || (colType == tablecompare::ColumnDataType::Auto && effNumTol > 0.0)) {
        bool leftOk = false;
        bool rightOk = false;
        const double leftValue = fieldText(left).toDouble(&leftOk);
        const double rightValue = fieldText(right).toDouble(&rightOk);
        if (leftOk && rightOk
            && qAbs(leftValue - rightValue) <= qMax(0.0, effNumTol)) {
            return true;
        }
        if (colType == tablecompare::ColumnDataType::Number) {
            return false;
        }
    }
    if (colType == tablecompare::ColumnDataType::DateTime || (colType == tablecompare::ColumnDataType::Auto && effDtTol > 0)) {
        QDateTime leftValue = QDateTime::fromString(fieldText(left),
                                                    Qt::ISODateWithMs);
        QDateTime rightValue = QDateTime::fromString(fieldText(right),
                                                     Qt::ISODateWithMs);
        if (!leftValue.isValid()) {
            leftValue = QDateTime::fromString(fieldText(left), Qt::ISODate);
        }
        if (!rightValue.isValid()) {
            rightValue = QDateTime::fromString(fieldText(right), Qt::ISODate);
        }
        const qint64 toleranceMilliseconds = qMax<qint64>(0, effDtTol) * 1000ll;
        if (leftValue.isValid() && rightValue.isValid()
            && qAbs(leftValue.msecsTo(rightValue)) <= toleranceMilliseconds) {
            return true;
        }
    }
    return false;
}

bool fieldsEqual(const QVector<QByteArray>& left,
                 const QVector<QByteArray>& right,
                 const tablecompare::TableCompareOptions& options)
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
                            const tablecompare::TableCompareOptions& options)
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

QStringList decodedFields(const QVector<QByteArray>& fields)
{
    QStringList values;
    for (int i = 0; i < fields.size(); ++i) {
        values.append(fieldText(fields.at(i)));
    }
    return values;
}

QVector<int> effectiveKeyColumns(const tablecompare::TableCompareOptions& options)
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
                      const tablecompare::TableCompareOptions& options,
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

qint64 recordMemoryBytes(const TableRecord& record)
{
    qint64 bytes = 256 + record.matchKey.size()
        + static_cast<qint64>(record.key.size() + record.preview.size()) * 2;
    for (int i = 0; i < record.fields.size(); ++i) {
        bytes += 32 + record.fields.at(i).size();
    }
    return bytes;
}

bool recordLess(const TableRecord& left, const TableRecord& right)
{
    if (left.matchKey != right.matchKey) {
        return left.matchKey < right.matchKey;
    }
    return left.rowNumber < right.rowNumber;
}

void writeRunRecord(QDataStream* stream, const TableRecord& record)
{
    *stream << record.rowNumber
            << record.offset
            << record.fields
            << record.matchKey
            << record.key
            << record.preview;
}

class SortedRunReader {
public:
    explicit SortedRunReader(const QString& path)
        : file_(path), stream_(&file_)
    {
        stream_.setVersion(QDataStream::Qt_5_12);
    }

    bool open(QString* error)
    {
        if (!file_.open(QIODevice::ReadOnly)) {
            *error = text("无法读取表格排序临时文件：") + file_.errorString();
            return false;
        }
        return true;
    }

    bool read(TableRecord* record, bool* atEnd, QString* error)
    {
        if (file_.atEnd()) {
            *atEnd = true;
            return true;
        }
        stream_ >> record->rowNumber
                >> record->offset
                >> record->fields
                >> record->matchKey
                >> record->key
                >> record->preview;
        if (stream_.status() != QDataStream::Ok) {
            *error = text("表格排序临时文件已损坏或读取失败：") + file_.fileName();
            return false;
        }
        *atEnd = false;
        return true;
    }

private:
    QFile file_;
    QDataStream stream_;
};

bool writeSortedRun(const QString& path,
                    QVector<TableRecord>* records,
                    QString* error)
{
    std::sort(records->begin(), records->end(), recordLess);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = text("无法创建表格排序临时文件：") + file.errorString();
        return false;
    }
    QDataStream stream(&file);
    stream.setVersion(QDataStream::Qt_5_12);
    for (int i = 0; i < records->size(); ++i) {
        writeRunRecord(&stream, records->at(i));
        if (stream.status() != QDataStream::Ok) {
            *error = text("写入表格排序临时文件失败：") + file.errorString();
            return false;
        }
    }
    if (!file.flush() || file.error() != QFile::NoError) {
        *error = text("刷新表格排序临时文件失败：") + file.errorString();
        return false;
    }
    records->clear();
    return true;
}

bool buildSortedRuns(DelimitedRecordReader* reader,
                     const tablecompare::TableCompareOptions& options,
                     const QVector<int>& columnOrder,
                     const QVector<int>& keyColumns,
                     const QString& directory,
                     const QString& prefix,
                     tablecompare::CancelCallback shouldCancel,
                     const std::function<void()>& reportProgress,
                     QStringList* runs,
                     QString* error,
                     bool* canceled)
{
    QVector<TableRecord> records;
    qint64 memoryBytes = 0;
    quint64 lastProgressBytes = reader->bytesRead();
    int runIndex = 0;
    while (true) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        TableRecord record;
        if (!readRecord(reader, options, columnOrder, keyColumns, &record, error)) {
            break;
        }
        memoryBytes += recordMemoryBytes(record);
        records.append(record);
        if (reader->bytesRead() - lastProgressBytes >= 1024ull * 1024ull) {
            reportProgress();
            lastProgressBytes = reader->bytesRead();
        }
        if (memoryBytes >= options.sortMemoryBytes) {
            const QString path = QDir(directory).filePath(
                prefix + text("_run_%1.bin").arg(runIndex++));
            if (!writeSortedRun(path, &records, error)) {
                return false;
            }
            runs->append(path);
            memoryBytes = 0;
        }
    }
    if (reader->canceled()) {
        *canceled = true;
        return false;
    }
    if (reader->failed()) {
        *error = reader->error();
        return false;
    }
    if (!error->isEmpty()) {
        return false;
    }
    if (!records.isEmpty()) {
        const QString path = QDir(directory).filePath(
            prefix + text("_run_%1.bin").arg(runIndex));
        if (!writeSortedRun(path, &records, error)) {
            return false;
        }
        runs->append(path);
    }
    reportProgress();
    return true;
}

struct MergeItem {
    TableRecord record;
    int readerIndex;
};

struct MergeItemGreater {
    bool operator()(const MergeItem& left, const MergeItem& right) const
    {
        return recordLess(right.record, left.record);
    }
};

bool mergeRunGroup(const QStringList& inputs,
                   const QString& output,
                   tablecompare::CancelCallback shouldCancel,
                   const std::function<void()>& reportProgress,
                   QString* error,
                   bool* canceled)
{
    QVector<SortedRunReader*> readers;
    QVector<MergeItem> heap;
    for (int i = 0; i < inputs.size(); ++i) {
        SortedRunReader* reader = new SortedRunReader(inputs.at(i));
        if (!reader->open(error)) {
            delete reader;
            for (int j = 0; j < readers.size(); ++j) {
                delete readers.at(j);
            }
            return false;
        }
        readers.append(reader);
        MergeItem item;
        item.readerIndex = i;
        bool atEnd = false;
        if (!reader->read(&item.record, &atEnd, error)) {
            for (int j = 0; j < readers.size(); ++j) {
                delete readers.at(j);
            }
            return false;
        }
        if (!atEnd) {
            heap.append(item);
        }
    }
    std::make_heap(heap.begin(), heap.end(), MergeItemGreater());

    QFile file(output);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = text("无法创建表格归并临时文件：") + file.errorString();
        for (int i = 0; i < readers.size(); ++i) {
            delete readers.at(i);
        }
        return false;
    }
    QDataStream stream(&file);
    stream.setVersion(QDataStream::Qt_5_12);
    quint64 recordsWritten = 0;
    while (!heap.isEmpty()) {
        if ((recordsWritten & 1023ull) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            for (int i = 0; i < readers.size(); ++i) {
                delete readers.at(i);
            }
            return false;
        }
        std::pop_heap(heap.begin(), heap.end(), MergeItemGreater());
        MergeItem item = heap.takeLast();
        writeRunRecord(&stream, item.record);
        if (stream.status() != QDataStream::Ok) {
            *error = text("写入表格归并临时文件失败：") + file.errorString();
            for (int i = 0; i < readers.size(); ++i) {
                delete readers.at(i);
            }
            return false;
        }
        ++recordsWritten;
        bool atEnd = false;
        if (!readers.at(item.readerIndex)->read(&item.record, &atEnd, error)) {
            for (int i = 0; i < readers.size(); ++i) {
                delete readers.at(i);
            }
            return false;
        }
        if (!atEnd) {
            heap.append(item);
            std::push_heap(heap.begin(), heap.end(), MergeItemGreater());
        }
        if ((recordsWritten & 8191ull) == 0) {
            reportProgress();
        }
    }
    if (!file.flush() || file.error() != QFile::NoError) {
        *error = text("刷新表格归并临时文件失败：") + file.errorString();
        for (int i = 0; i < readers.size(); ++i) {
            delete readers.at(i);
        }
        return false;
    }
    file.close();
    for (int i = 0; i < readers.size(); ++i) {
        delete readers.at(i);
    }
    for (int i = 0; i < inputs.size(); ++i) {
        QFile::remove(inputs.at(i));
    }
    reportProgress();
    return true;
}

bool collapseSortedRuns(QStringList* runs,
                        const QString& directory,
                        const QString& prefix,
                        tablecompare::CancelCallback shouldCancel,
                        const std::function<void()>& reportProgress,
                        QString* error,
                        bool* canceled)
{
    const int fanIn = 32;
    int pass = 0;
    while (runs->size() > 1) {
        QStringList next;
        for (int start = 0; start < runs->size(); start += fanIn) {
            const QStringList group = runs->mid(start, fanIn);
            if (group.size() == 1) {
                next.append(group.first());
                continue;
            }
            const QString output = QDir(directory).filePath(
                prefix + text("_merge_%1_%2.bin").arg(pass).arg(start / fanIn));
            if (!mergeRunGroup(group,
                               output,
                               shouldCancel,
                               reportProgress,
                               error,
                               canceled)) {
                return false;
            }
            next.append(output);
        }
        *runs = next;
        ++pass;
    }
    return true;
}

} // namespace

namespace tablecompare {

TableDifference::TableDifference()
    : kind(Modified),
      rowA(0),
      rowB(0),
      offsetA(0),
      offsetB(0),
      fieldCountA(0),
      fieldCountB(0)
{
}

TableCompareOptions::TableCompareOptions()
    : delimiter(','),
      delimiterB(0),
      hasHeader(true),
      keyColumn(-1),
      ignoreWhitespace(false),
      ignoreCase(false),
      alignColumnsByHeader(false),
      numericTolerance(0.0),
      dateTimeToleranceSeconds(0),
      xlsxSheetName(),
      leftSheetName(),
      rightSheetName(),
      leftHtmlTable(0),
      rightHtmlTable(0),
      mergeMode(0),
      formulaMode(0),
      sortByKeyColumns(false),
      sortMemoryBytes(64ll * 1024ll * 1024ll),
      lookaheadRecords(16),
      maxRecordBytes(1024ll * 1024ll),
      maxDifferences(10000),
      maxEqualRows(0),
      stopAfterMaxDifferences(true)
{
}

TableProgress::TableProgress()
    : sizeA(0),
      sizeB(0),
      bytesReadA(0),
      bytesReadB(0),
      differencesFound(0),
      phase(ReadingRecords)
{
}

TableCompareResult::TableCompareResult()
    : ok(false),
      canceled(false),
      equal(false),
      maxDifferencesReached(false),
      equalRowsFound(0)
{
}

QString differenceKindName(DifferenceKind kind)
{
    switch (kind) {
    case Modified:
        return text("修改");
    case LeftOnly:
        return text("仅左侧");
    case RightOnly:
        return text("仅右侧");
    case HeaderDifferent:
        return text("表头不同");
    case Equal:
        return text("相同");
    }
    return QString();
}

TableCompareResult compareTables(const QString& pathA,
                                 const QString& pathB,
                                 const TableCompareOptions& options,
                                 CancelCallback shouldCancel,
                                 ProgressCallback onProgress)
{
    TableCompareResult result;
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile() || !infoB.exists() || !infoB.isFile()) {
        result.error = text("左侧或右侧表格文件不存在。");
        return result;
    }
    const char rightDelimiter = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
    if (options.delimiter == '"' || options.delimiter == '\r' || options.delimiter == '\n'
        || rightDelimiter == '"' || rightDelimiter == '\r' || rightDelimiter == '\n'
        || options.keyColumn < -1 || options.keyColumn > 4095
        || options.keyColumns.size() > 4096
        || options.numericTolerance < 0.0
        || options.numericTolerance > 1.0e100
        || options.dateTimeToleranceSeconds < 0
        || options.dateTimeToleranceSeconds > 315360000ll
        || options.sortMemoryBytes < 1024ll * 1024ll
        || options.sortMemoryBytes > 512ll * 1024ll * 1024ll
        || (options.alignColumnsByHeader && !options.hasHeader)
        || options.lookaheadRecords < 1 || options.lookaheadRecords > 1024
        || options.maxRecordBytes < 2 || options.maxRecordBytes > 64ll * 1024ll * 1024ll
        || options.maxDifferences == 0) {
        result.error = text("表格比较参数超出有效范围。");
        return result;
    }
    const QVector<int> keyColumns = effectiveKeyColumns(options);
    if (options.sortByKeyColumns && keyColumns.isEmpty()) {
        result.error = text("按关键列外部排序需要至少一个关键列。");
        return result;
    }
    if (options.sortByKeyColumns
        && !options.sortTemporaryDirectory.trimmed().isEmpty()
        && !QFileInfo(options.sortTemporaryDirectory.trimmed()).isDir()) {
        result.error = text("表格排序临时目录不存在或不是目录。");
        return result;
    }
    QSet<int> uniqueKeyColumns;
    for (int i = 0; i < keyColumns.size(); ++i) {
        const int column = keyColumns.at(i);
        if (column < 0 || column > 4095 || uniqueKeyColumns.contains(column)) {
            result.error = text("关键列必须是 0 到 4095 之间且不重复的列编号。");
            return result;
        }
        uniqueKeyColumns.insert(column);
    }
    for (QSet<int>::const_iterator it = options.ignoredColumns.constBegin();
         it != options.ignoredColumns.constEnd(); ++it) {
        const int column = *it;
        if (column < 0 || column > 4095 || uniqueKeyColumns.contains(column)) {
            result.error = text("忽略列参数无效，且关键列不能被忽略。");
            return result;
        }
    }

    result.progress.sizeA = static_cast<quint64>(infoA.size());
    result.progress.sizeB = static_cast<quint64>(infoB.size());
    const QDateTime modifiedA = infoA.lastModified();
    const QDateTime modifiedB = infoB.lastModified();
    DelimitedRecordReader readerA(pathA,
                                  options.delimiter,
                                  options.maxRecordBytes,
                                  shouldCancel);
    DelimitedRecordReader readerB(pathB,
                                  rightDelimiter,
                                  options.maxRecordBytes,
                                  shouldCancel);
    if (!readerA.open() || !readerB.open()) {
        result.error = readerA.failed() ? readerA.error() : readerB.error();
        return result;
    }

    const auto updateProgress = [&]() {
        result.progress.bytesReadA = readerA.bytesRead();
        result.progress.bytesReadB = readerB.bytesRead();
        if (onProgress) {
            onProgress(result.progress);
        }
    };
    const auto inputsUnchanged = [&]() {
        const QFileInfo currentA(pathA);
        const QFileInfo currentB(pathB);
        return currentA.exists() && currentA.isFile()
            && currentB.exists() && currentB.isFile()
            && currentA.size() == infoA.size()
            && currentB.size() == infoB.size()
            && currentA.lastModified() == modifiedA
            && currentB.lastModified() == modifiedB;
    };
    const auto appendDifference = [&](DifferenceKind kind,
                                      const TableRecord* left,
                                      const TableRecord* right) {
        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            return;
        }
        ++result.progress.differencesFound;
        if (static_cast<quint64>(result.differences.size()) < options.maxDifferences
            && result.differences.size() < (std::numeric_limits<int>::max)()) {
            TableDifference difference;
            difference.kind = kind;
            if (left) {
                difference.rowA = left->rowNumber;
                difference.offsetA = left->offset;
                difference.previewA = left->preview;
                difference.key = left->key;
            }
            if (right) {
                difference.rowB = right->rowNumber;
                difference.offsetB = right->offset;
                difference.previewB = right->preview;
                if (difference.key.isEmpty()) {
                    difference.key = right->key;
                }
            }
            if (left && right) {
                TableCompareOptions differenceOptions = options;
                if (kind == HeaderDifferent) {
                    differenceOptions.numericTolerance = 0.0;
                    differenceOptions.dateTimeToleranceSeconds = 0;
                }
                difference.changedColumns = changedColumns(
                    left->fields, right->fields, differenceOptions);
            }
            captureFieldPreviews(left, right, &difference);
            result.differences.append(difference);
        }
        if (result.progress.differencesFound >= options.maxDifferences) {
            result.maxDifferencesReached = true;
        }
    };
    const auto appendEqual = [&](const TableRecord* left,
                                 const TableRecord* right) {
        ++result.equalRowsFound;
        if (options.maxEqualRows == 0
            || static_cast<quint64>(result.equalRows.size()) >= options.maxEqualRows
            || result.equalRows.size() >= (std::numeric_limits<int>::max)()) {
            return;
        }
        TableDifference row;
        row.kind = Equal;
        if (left) {
            row.rowA = left->rowNumber;
            row.offsetA = left->offset;
            row.previewA = left->preview;
            row.key = left->key;
            row.fieldCountA = left->fields.size();
        }
        if (right) {
            row.rowB = right->rowNumber;
            row.offsetB = right->offset;
            row.previewB = right->preview;
            if (row.key.isEmpty()) {
                row.key = right->key;
            }
            row.fieldCountB = right->fields.size();
        }
        result.equalRows.append(row);
    };

    QVector<int> rightColumnOrder;
    if (options.hasHeader) {
        QVector<QByteArray> rawA;
        QVector<QByteArray> rawB;
        quint64 row = 0;
        quint64 offset = 0;
        const bool hasA = readerA.read(&rawA, &row, &offset);
        const bool hasB = readerB.read(&rawB, &row, &offset);
        if (readerA.canceled() || readerB.canceled()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        if (readerA.failed() || readerB.failed()) {
            result.error = readerA.failed() ? readerA.error() : readerB.error();
            updateProgress();
            return result;
        }
        if (!hasA || !hasB) {
            result.error = text("启用表头时两个表格都必须至少包含一条记录。");
            updateProgress();
            return result;
        }
        QVector<QByteArray> normalizedA;
        QVector<QByteArray> normalizedB;
        for (int i = 0; i < rawA.size(); ++i) {
            normalizedA.append(normalizedField(rawA.at(i), options));
        }
        for (int i = 0; i < rawB.size(); ++i) {
            normalizedB.append(normalizedField(rawB.at(i), options));
        }
        result.headerA = decodedFields(rawA);
        result.headerB = decodedFields(rawB);
        bool sameColumns = false;
        if (options.alignColumnsByHeader
            && !buildColumnOrder(normalizedA,
                                 normalizedB,
                                 options,
                                 &rightColumnOrder,
                                 &sameColumns,
                                 &result.error)) {
            updateProgress();
            return result;
        }
        for (int i = 0; i < keyColumns.size(); ++i) {
            const int kc = keyColumns.at(i);
            const bool rightKeyValid = !rightColumnOrder.isEmpty()
                ? (kc < rightColumnOrder.size() && rightColumnOrder.at(kc) >= 0)
                : (kc < normalizedB.size());
            if (kc >= normalizedA.size() || !rightKeyValid) {
                result.error = text("关键列超出表头列数。");
                updateProgress();
                return result;
            }
        }
        QVector<QByteArray> comparableB = normalizedB;
        if (!rightColumnOrder.isEmpty()) {
            QHash<QString, QString> foldedMap;
            for (auto it = options.columnNameMapping.constBegin();
                 it != options.columnNameMapping.constEnd(); ++it) {
                foldedMap.insert(it.key().trimmed().toCaseFolded(),
                                 it.value().trimmed().toCaseFolded());
            }
            comparableB.clear();
            comparableB.reserve(rightColumnOrder.size());
            for (int i = 0; i < rightColumnOrder.size(); ++i) {
                const int src = rightColumnOrder.at(i);
                if (src < 0 || src >= normalizedB.size()) {
                    comparableB.append(QByteArray());
                } else if (!foldedMap.isEmpty() && i < normalizedA.size()
                           && !isIgnoredColumn(i, options)) {
                    const QString lk = fieldText(normalizedA.at(i)).trimmed().toCaseFolded();
                    const QString rk = fieldText(normalizedB.at(src)).trimmed().toCaseFolded();
                    if (foldedMap.contains(lk) && foldedMap.value(lk) == rk) {
                        comparableB.append(normalizedA.at(i));
                    } else {
                        comparableB.append(normalizedB.at(src));
                    }
                } else {
                    comparableB.append(normalizedB.at(src));
                }
            }
            result.rightColumnOrder = rightColumnOrder;
        }
        TableCompareOptions headerOptions = options;
        headerOptions.numericTolerance = 0.0;
        headerOptions.dateTimeToleranceSeconds = 0;
        if (!fieldsEqual(normalizedA, comparableB, headerOptions)) {
            TableRecord headerA;
            headerA.rowNumber = 1;
            headerA.offset = 0;
            headerA.fields = normalizedA;
            headerA.preview = fieldsPreview(rawA);
            headerA.key = text("表头");
            TableRecord headerB;
            headerB.rowNumber = 1;
            headerB.offset = 0;
            headerB.fields = comparableB;
            headerB.preview = fieldsPreview(rawB);
            headerB.key = text("表头");
            appendDifference(HeaderDifferent, &headerA, &headerB);
        }
    }

    if (options.sortByKeyColumns) {
        const QString temporaryRoot = options.sortTemporaryDirectory.trimmed().isEmpty()
            ? QDir::tempPath()
            : options.sortTemporaryDirectory.trimmed();
        QTemporaryDir temporaryDirectory(
            QDir(temporaryRoot).filePath(text("Compare_table_sort_XXXXXX")));
        if (!temporaryDirectory.isValid()) {
            result.error = text("无法创建表格排序临时目录：") + temporaryRoot;
            updateProgress();
            return result;
        }

        QStringList leftRuns;
        QStringList rightRuns;
        bool sortCanceled = false;
        const std::function<void()> reportProgress = [&]() { updateProgress(); };
        if (!buildSortedRuns(&readerA,
                             options,
                             QVector<int>(),
                             keyColumns,
                             temporaryDirectory.path(),
                             text("left"),
                             shouldCancel,
                             reportProgress,
                             &leftRuns,
                             &result.error,
                             &sortCanceled)
            || !buildSortedRuns(&readerB,
                                options,
                                rightColumnOrder,
                                keyColumns,
                                temporaryDirectory.path(),
                                text("right"),
                                shouldCancel,
                                reportProgress,
                                &rightRuns,
                                &result.error,
                                &sortCanceled)) {
            result.canceled = sortCanceled;
            updateProgress();
            return result;
        }
        result.progress.phase = SortingRuns;
        updateProgress();
        if (!collapseSortedRuns(&leftRuns,
                                   temporaryDirectory.path(),
                                   text("left"),
                                   shouldCancel,
                                   reportProgress,
                                   &result.error,
                                   &sortCanceled)
            || !collapseSortedRuns(&rightRuns,
                                   temporaryDirectory.path(),
                                   text("right"),
                                   shouldCancel,
                                   reportProgress,
                                   &result.error,
                                   &sortCanceled)) {
            result.canceled = sortCanceled;
            updateProgress();
            return result;
        }

        result.progress.phase = ComparingSortedRecords;
        updateProgress();

        SortedRunReader* leftRun = 0;
        SortedRunReader* rightRun = 0;
        if (!leftRuns.isEmpty()) {
            leftRun = new SortedRunReader(leftRuns.first());
            if (!leftRun->open(&result.error)) {
                delete leftRun;
                updateProgress();
                return result;
            }
        }
        if (!rightRuns.isEmpty()) {
            rightRun = new SortedRunReader(rightRuns.first());
            if (!rightRun->open(&result.error)) {
                delete leftRun;
                delete rightRun;
                updateProgress();
                return result;
            }
        }

        TableRecord leftRecord;
        TableRecord rightRecord;
        bool leftAtEnd = leftRun == 0;
        bool rightAtEnd = rightRun == 0;
        if (leftRun && !leftRun->read(&leftRecord, &leftAtEnd, &result.error)) {
            delete leftRun;
            delete rightRun;
            updateProgress();
            return result;
        }
        if (rightRun && !rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
            delete leftRun;
            delete rightRun;
            updateProgress();
            return result;
        }

        quint64 recordsCompared = 0;
        while ((!leftAtEnd || !rightAtEnd)
               && !(result.maxDifferencesReached && options.stopAfterMaxDifferences)) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                delete leftRun;
                delete rightRun;
                updateProgress();
                return result;
            }
            if (leftAtEnd) {
                appendDifference(RightOnly, 0, &rightRecord);
                if (!rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else if (rightAtEnd) {
                appendDifference(LeftOnly, &leftRecord, 0);
                if (!leftRun->read(&leftRecord, &leftAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else if (leftRecord.matchKey == rightRecord.matchKey) {
                if (!fieldsEqual(leftRecord.fields, rightRecord.fields, options)) {
                    appendDifference(Modified, &leftRecord, &rightRecord);
                } else {
                    appendEqual(&leftRecord, &rightRecord);
                }
                if (!leftRun->read(&leftRecord, &leftAtEnd, &result.error)
                    || !rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else if (leftRecord.matchKey < rightRecord.matchKey) {
                appendDifference(LeftOnly, &leftRecord, 0);
                if (!leftRun->read(&leftRecord, &leftAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else {
                appendDifference(RightOnly, 0, &rightRecord);
                if (!rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            }
            if ((++recordsCompared & 1023ull) == 0) {
                updateProgress();
            }
        }
        delete leftRun;
        delete rightRun;
        updateProgress();
        if (!inputsUnchanged()) {
            result.error = text("比较期间表格文件发生变化，请重新比较。");
            return result;
        }
        result.equal = result.progress.differencesFound == 0;
        result.ok = true;
        return result;
    }

    QVector<TableRecord> left;
    QVector<TableRecord> right;
    const int bufferSize = !keyColumns.isEmpty() ? options.lookaheadRecords + 1 : 1;
    QString recordError;
    while (!(result.maxDifferencesReached && options.stopAfterMaxDifferences)) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        fillBuffer(&left,
                   &readerA,
                   options,
                   QVector<int>(),
                   keyColumns,
                   bufferSize,
                   &recordError);
        fillBuffer(&right,
                   &readerB,
                   options,
                   rightColumnOrder,
                   keyColumns,
                   bufferSize,
                   &recordError);
        if (readerA.canceled() || readerB.canceled()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        if (readerA.failed() || readerB.failed() || !recordError.isEmpty()) {
            result.error = !recordError.isEmpty()
                ? recordError
                : (readerA.failed() ? readerA.error() : readerB.error());
            updateProgress();
            return result;
        }
        updateProgress();
        if (left.isEmpty() && right.isEmpty()) {
            break;
        }
        if (left.isEmpty()) {
            appendDifference(RightOnly, 0, &right.first());
            right.removeFirst();
        } else if (right.isEmpty()) {
            appendDifference(LeftOnly, &left.first(), 0);
            left.removeFirst();
        } else if (keyColumns.isEmpty()
                   || left.first().matchKey == right.first().matchKey) {
            if (!fieldsEqual(left.first().fields, right.first().fields, options)) {
                appendDifference(Modified, &left.first(), &right.first());
            } else {
                appendEqual(&left.first(), &right.first());
            }
            left.removeFirst();
            right.removeFirst();
        } else {
            int leftIndex = -1;
            int rightIndex = -1;
            if (findResync(left, right, &leftIndex, &rightIndex)) {
                const int paired = qMin(leftIndex, rightIndex);
                for (int i = 0; i < paired; ++i) {
                    appendDifference(Modified, &left.at(i), &right.at(i));
                }
                for (int i = paired; i < leftIndex; ++i) {
                    appendDifference(LeftOnly, &left.at(i), 0);
                }
                for (int i = paired; i < rightIndex; ++i) {
                    appendDifference(RightOnly, 0, &right.at(i));
                }
                left.remove(0, leftIndex);
                right.remove(0, rightIndex);
            } else {
                appendDifference(Modified, &left.first(), &right.first());
                left.removeFirst();
                right.removeFirst();
            }
        }
    }

    updateProgress();
    if (!inputsUnchanged()) {
        result.error = text("比较期间表格文件发生变化，请重新比较。");
        return result;
    }
    result.equal = result.progress.differencesFound == 0;
    result.ok = true;
    return result;
}

namespace {

bool parseCsvFileWithEncoding(const QString& filePath,
                              char delimiter,
                              atomicwriter::FileSnapshot* snapshotOut,
                              QVector<QStringList>* rowsOut,
                              QString* error)
{
    if (filePath.isEmpty()) {
        if (error) *error = text("目标表格文件路径不能为空。");
        return false;
    }
    const QString lower = filePath.toLower();
    if (lower.endsWith(QLatin1String(".xlsx")) || lower.endsWith(QLatin1String(".html"))
        || lower.endsWith(QLatin1String(".htm"))) {
        if (error) *error = text("当前仅支持直接读写 CSV / TSV / 文本分隔表格文件，XLSX 与 HTML 请先导出再编辑。");
        return false;
    }
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = text("目标表格文件不存在：") + filePath;
        return false;
    }
    constexpr qint64 kMaxEditableCsvBytes = 64ll * 1024ll * 1024ll;
    if (info.size() > kMaxEditableCsvBytes) {
        if (error) *error = text("表格文件超过 64 MiB 直接编辑安全上限，已保护原文件不修改。");
        return false;
    }
    atomicwriter::FileSnapshot snapshot;
    if (!atomicwriter::captureSnapshot(filePath, &snapshot, error, kMaxEditableCsvBytes)) {
        return false;
    }
    QFile inFile(filePath);
    if (!inFile.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法读取表格文件：") + filePath;
        return false;
    }
    const QByteArray raw = inFile.readAll();
    inFile.close();

    const int bomLen = textcodec::bomLength(raw, snapshot.encoding);
    const QByteArray body = bomLen > 0 ? raw.mid(bomLen) : raw;
    const QString content = textcodec::decodeLine(body, snapshot.encoding);
    const QChar delimChar = QLatin1Char(delimiter == '\0' ? ',' : delimiter);

    rowsOut->clear();
    QStringList currentRow;
    QString field;
    bool inQuotes = false;
    const int n = content.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = content.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && content.at(i + 1) == QLatin1Char('"')) {
                    field.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(ch);
            }
        } else {
            if (ch == QLatin1Char('"') && field.isEmpty()) {
                inQuotes = true;
            } else if (ch == delimChar) {
                currentRow.append(field);
                field.clear();
            } else if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) {
                if (ch == QLatin1Char('\r') && i + 1 < n && content.at(i + 1) == QLatin1Char('\n')) {
                    ++i;
                }
                currentRow.append(field);
                field.clear();
                rowsOut->append(currentRow);
                currentRow.clear();
            } else {
                field.append(ch);
            }
        }
    }
    if (!field.isEmpty() || !currentRow.isEmpty()) {
        currentRow.append(field);
        rowsOut->append(currentRow);
    }
    if (snapshotOut) {
        *snapshotOut = snapshot;
    }
    return true;
}

} // namespace

bool readCsvCell(const QString& filePath,
                 char delimiter,
                 quint64 oneBasedRow,
                 int zeroBasedCol,
                 QString* valueOut,
                 QString* error)
{
    if (!valueOut || oneBasedRow == 0 || zeroBasedCol < 0) {
        if (error) *error = text("单元格读取参数无效。");
        return false;
    }
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, nullptr, &rows, error)) {
        return false;
    }
    if (oneBasedRow > static_cast<quint64>(rows.size())) {
        if (error) *error = text("目标行号超出表格总行数。");
        return false;
    }
    const QStringList& targetRow = rows.at(static_cast<int>(oneBasedRow - 1));
    *valueOut = zeroBasedCol < targetRow.size() ? targetRow.at(zeroBasedCol) : QString();
    return true;
}

bool updateCsvCellAtomically(const QString& filePath,
                             char delimiter,
                             quint64 oneBasedRow,
                             int zeroBasedCol,
                             const QString& newValue,
                             QString* error)
{
    if (filePath.isEmpty() || oneBasedRow == 0 || zeroBasedCol < 0) {
        if (error) *error = text("单元格编辑参数无效。");
        return false;
    }
    atomicwriter::FileSnapshot snapshot;
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, &snapshot, &rows, error)) {
        return false;
    }
    if (oneBasedRow > static_cast<quint64>(rows.size())) {
        if (error) *error = text("目标行号超出表格总行数。");
        return false;
    }
    QStringList& targetRow = rows[static_cast<int>(oneBasedRow - 1)];
    while (targetRow.size() <= zeroBasedCol) {
        targetRow.append(QString());
    }
    targetRow[zeroBasedCol] = newValue;

    const QChar delimChar = QLatin1Char(delimiter == '\0' ? ',' : delimiter);
    auto escapeCsvField = [delimChar](const QString& s) -> QString {
        if (s.contains(delimChar) || s.contains(QLatin1Char('"'))
            || s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r'))) {
            QString quoted = s;
            quoted.replace(QLatin1Char('"'), QStringLiteral("\"\""));
            return QLatin1Char('"') + quoted + QLatin1Char('"');
        }
        return s;
    };

    QString serialized;
    for (int r = 0; r < rows.size(); ++r) {
        QStringList encoded;
        encoded.reserve(rows.at(r).size());
        for (const QString& cell : rows.at(r)) {
            encoded.append(escapeCsvField(cell));
        }
        serialized.append(encoded.join(delimChar));
        serialized.append(QLatin1Char('\n'));
    }

    return atomicwriter::writeTextDocument(filePath, serialized, &snapshot, nullptr, error);
}

} // namespace tablecompare
