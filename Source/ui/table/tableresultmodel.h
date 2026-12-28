#ifndef TABLERESULTMODEL_H
#define TABLERESULTMODEL_H

#include "tablecomparer.h"

#include <QAbstractTableModel>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

namespace tableui {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString rowText(quint64 row);
QString excelColumnName(int zeroBasedColumn);
QString columnLabel(int column, const QStringList& headers);
QString columnsText(const QVector<int>& columns, const QStringList& headers);
QString changedFieldsText(const tablecompare::TableDifference& difference,
                          const tablecompare::TableTextArena* arena,
                          bool left,
                          const QStringList& headers);

} // namespace tableui

class TableResultModel : public QAbstractTableModel {
public:
    struct Entry {
        bool isEqual;
        int index;
    };

    TableResultModel(QVector<tablecompare::TableDifference>* differences,
                     QVector<tablecompare::TableDifference>* equalRows,
                     QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    void setFilter(int filter);
    void setIgnoreMinorDifferences(bool ignore);
    void setSearchText(const QString& query);
    int totalRowsForMode() const;
    const tablecompare::TableDifference* differenceAtRow(int row) const;
    const QStringList& headers() const { return headers_; }
    const tablecompare::TableTextArena* arena() const { return arena_.get(); }
    void replaceResults(const QVector<tablecompare::TableDifference>& differences,
                        const QVector<tablecompare::TableDifference>& equalRows,
                        const QStringList& headers,
                        const std::shared_ptr<tablecompare::TableTextArena>& arena = {});

private:
    const tablecompare::TableDifference& rowAt(const Entry& entry) const;
    bool matchesSearch(const tablecompare::TableDifference& diff) const;
    void rebuildRows();
    QVariant value(const tablecompare::TableDifference& difference, int column) const;
    void sortRows();

    QVector<tablecompare::TableDifference>* differences_;
    QVector<tablecompare::TableDifference>* equalRows_;
    std::shared_ptr<tablecompare::TableTextArena> arena_;
    QStringList headers_;
    QVector<Entry> rows_;
    int filter_;
    bool ignoreMinor_;
    QString searchText_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
    bool sorted_ = false;
};

#endif // TABLERESULTMODEL_H
