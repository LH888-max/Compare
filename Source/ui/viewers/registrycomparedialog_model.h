#ifndef BFC_REGISTRYCOMPAREDIALOG_MODEL_H
#define BFC_REGISTRYCOMPAREDIALOG_MODEL_H

#include "registrycomparer.h"

#include <QAbstractTableModel>
#include <QString>
#include <QVector>

namespace registrycomparedialog_detail {

QString text(const char* value);
QString registryFieldStatus(const registrycompare::RegistryDifference& difference);
QString displayKeyAndValue(const registrycompare::RegistryDifference& difference);
QString displayValueData(const QString& type, const QString& rawData);

} // namespace registrycomparedialog_detail

class RegistryResultModel : public QAbstractTableModel {
public:
    explicit RegistryResultModel(QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;
    void refresh(const registrycompare::RegistryCompareResult* result,
                 int filterMode,
                 const QString& searchText = QString());

private:
    QVariant value(const registrycompare::RegistryDifference& difference, int column) const;
    void sortRows();

    QVector<registrycompare::RegistryDifference> entries_;
    QVector<int> rows_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_REGISTRYCOMPAREDIALOG_MODEL_H
