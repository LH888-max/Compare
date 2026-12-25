#ifndef BFC_TABLECOMPARER_INTERNAL_H
#define BFC_TABLECOMPARER_INTERNAL_H

#include "tablecomparer.h"
#include "tablefixedwidth.h"
#include "textcodec.h"

#include <QByteArray>
#include <QDataStream>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace tablecompare {
namespace detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct TableRecord {
    quint64 rowNumber = 0;
    quint64 offset = 0;
    QVector<QByteArray> fields;
    QByteArray matchKey;
    QString key;
    QString preview;
};

class DelimitedRecordReader {
public:
    DelimitedRecordReader(const QString& path,
                          char delimiter,
                          qint64 maxRecordBytes,
                          CancelCallback shouldCancel,
                          const QVector<int>& fixedWidths = QVector<int>());

    bool open();
    bool read(QVector<QByteArray>* fields, quint64* rowNumber, quint64* offset);
    quint64 bytesRead() const;
    bool failed() const { return failed_; }
    bool canceled() const { return canceled_; }
    bool atEnd() const { return eof_; }
    QString error() const { return error_; }

private:
    bool refill();
    bool peek(char* value);
    bool take(char* value);

    QFile file_;
    char delimiter_;
    QVector<int> fixedWidths_;
    qint64 maxRecordBytes_;
    CancelCallback shouldCancel_;
    textcodec::Encoding encoding_;
    QByteArray pendingUtf16_;
    QByteArray pendingGb18030_;
    QByteArray buffer_;
    int bufferPosition_;
    quint64 bytesConsumed_;
    quint64 recordNumber_;
    bool failed_;
    bool canceled_;
    bool eof_;
    QString error_;
};

class SortedRunReader {
public:
    explicit SortedRunReader(const QString& path);
    bool open(QString* error);
    bool read(TableRecord* record, bool* atEnd, QString* error);

private:
    QFile file_;
    QDataStream stream_;
};

QString fieldText(const QByteArray& field);
QByteArray normalizedField(const QByteArray& field, const TableCompareOptions& options);
QString fieldsPreview(const QVector<QByteArray>& fields);
void captureGridCells(const TableRecord* left,
                      const TableRecord* right,
                      TableDifference* row);
void captureFieldPreviews(const TableRecord* left,
                          const TableRecord* right,
                          TableDifference* difference);
bool readRecord(DelimitedRecordReader* reader,
                const TableCompareOptions& options,
                const QVector<int>& columnOrder,
                const QVector<int>& keyColumns,
                TableRecord* record,
                QString* error);
void fillBuffer(QVector<TableRecord>* buffer,
                DelimitedRecordReader* reader,
                const TableCompareOptions& options,
                const QVector<int>& columnOrder,
                const QVector<int>& keyColumns,
                int targetSize,
                QString* error);
bool isIgnoredColumn(int column, const TableCompareOptions& options);
bool isUnimportantColumn(int column, const TableCompareOptions& options);
bool isMinorDifference(const QVector<int>& changedCols, const TableCompareOptions& options);
bool fieldsEqual(const QVector<QByteArray>& left,
                 const QVector<QByteArray>& right,
                 const TableCompareOptions& options);
bool fieldsEquivalent(const QByteArray& left,
                      const QByteArray& right,
                      int column,
                      const TableCompareOptions& options);
bool keyToleranceActive(const QVector<int>& keyColumns,
                        const TableCompareOptions& options);
bool keysEquivalent(const TableRecord& left,
                    const TableRecord& right,
                    const QVector<int>& keyColumns,
                    const TableCompareOptions& options);
QByteArray sortField(const QByteArray& field,
                     int column,
                     const TableCompareOptions& options);
QVector<int> changedColumns(const QVector<QByteArray>& left,
                            const QVector<QByteArray>& right,
                            const TableCompareOptions& options);
bool findResync(const QVector<TableRecord>& left,
                const QVector<TableRecord>& right,
                int* leftIndex,
                int* rightIndex);
bool findKeyResync(const QVector<TableRecord>& left,
                   const QVector<TableRecord>& right,
                   const QVector<int>& keyColumns,
                   const TableCompareOptions& options,
                   int* leftIndex,
                   int* rightIndex);
QStringList decodedFields(const QVector<QByteArray>& fields);
QVector<int> effectiveKeyColumns(const TableCompareOptions& options);
bool buildColumnOrder(const QVector<QByteArray>& left,
                      const QVector<QByteArray>& right,
                      const TableCompareOptions& options,
                      QVector<int>* rightColumnOrder,
                      bool* sameColumns,
                      QString* error);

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
                     bool* canceled);
bool collapseSortedRuns(QStringList* runs,
                        const QString& directory,
                        const QString& prefix,
                        CancelCallback shouldCancel,
                        const std::function<void()>& reportProgress,
                        QString* error,
                        bool* canceled);

bool compareUnsortedTables(
    DelimitedRecordReader* readerA,
    DelimitedRecordReader* readerB,
    const TableCompareOptions& options,
    const QVector<int>& rightColumnOrder,
    CancelCallback shouldCancel,
    const std::function<void()>& updateProgress,
    const std::function<void(DifferenceKind, const TableRecord*, const TableRecord*)>& appendDifference,
    const std::function<void(const TableRecord*, const TableRecord*)>& appendEqual,
    const std::function<bool()>& shouldStop,
    QString* error,
    bool* canceled);

} // namespace detail
} // namespace tablecompare

#endif // BFC_TABLECOMPARER_INTERNAL_H
