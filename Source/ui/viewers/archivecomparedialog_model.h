#ifndef BFC_ARCHIVECOMPAREDIALOG_MODEL_H
#define BFC_ARCHIVECOMPAREDIALOG_MODEL_H

#include "archivecomparer.h"

#include <QAbstractTableModel>
#include <QString>
#include <QVector>

namespace archivecomparedialog_detail {

QString text(const char* value);
QString formatBytes(quint64 bytes);
QString sizeText(bool available, quint64 size);
qint64 effectiveModifiedMs(const archivecompare::ArchiveEntry& entry);
QString timeText(bool available, const archivecompare::ArchiveEntry& entry);
QString methodText(bool available, quint16 method);
QString crcText(bool available, quint32 crc32);

} // namespace archivecomparedialog_detail

class ArchiveResultModel : public QAbstractTableModel {
public:
    ArchiveResultModel(const QVector<archivecompare::ArchiveDifference>* differences,
                       QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    void setFilter(int filter);
    void setSearchText(const QString& searchText);
    void clearAndReset(QVector<archivecompare::ArchiveDifference>* target);
    void refresh();

private:
    QVariant value(const archivecompare::ArchiveDifference& difference, int column) const;
    bool matchesFilter(const archivecompare::ArchiveDifference& difference) const;
    void rebuildRows();
    void sortRows();

    const QVector<archivecompare::ArchiveDifference>* differences_;
    QVector<int> rows_;
    int filter_;
    QString searchText_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_ARCHIVECOMPAREDIALOG_MODEL_H
