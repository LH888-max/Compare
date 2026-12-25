#ifndef BFC_MEDIACOMPAREPAGE_MODEL_H
#define BFC_MEDIACOMPAREPAGE_MODEL_H

#include "mediacomparer.h"

#include <QAbstractTableModel>
#include <QString>
#include <QStringList>

namespace mediacomparepage_detail {

QString text(const char* value);

} // namespace mediacomparepage_detail

class MediaResultModel : public QAbstractTableModel {
public:
    explicit MediaResultModel(QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    void refresh(const mediacompare::MediaCompareResult* result,
                 bool differencesOnly,
                 const QString& filterText = QString());

private:
    QVariant displayValue(const QString& field, int column) const;
    void sortFields();

    const mediacompare::MediaCompareResult* result_;
    QStringList fields_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_MEDIACOMPAREPAGE_MODEL_H
