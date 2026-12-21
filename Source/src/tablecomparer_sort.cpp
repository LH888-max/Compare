#include "tablecomparer_internal.h"

#include <QDir>

#include <algorithm>
#include <functional>

namespace tablecompare {
namespace detail {

namespace {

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
                   CancelCallback shouldCancel,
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

} // namespace

SortedRunReader::SortedRunReader(const QString& path)
    : file_(path), stream_(&file_)
{
    stream_.setVersion(QDataStream::Qt_5_12);
}

bool SortedRunReader::open(QString* error)
{
    if (!file_.open(QIODevice::ReadOnly)) {
        *error = text("无法读取表格排序临时文件：") + file_.errorString();
        return false;
    }
    return true;
}

bool SortedRunReader::read(TableRecord* record, bool* atEnd, QString* error)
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

bool buildSortedRuns(DelimitedRecordReader* reader,
                     const TableCompareOptions& options,
                     const QVector<int>& columnOrder,
                     const QVector<int>& keyColumns,
                     const QString& directory,
                     const QString& prefix,
                     CancelCallback shouldCancel,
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

bool collapseSortedRuns(QStringList* runs,
                        const QString& directory,
                        const QString& prefix,
                        CancelCallback shouldCancel,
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

} // namespace detail
} // namespace tablecompare
