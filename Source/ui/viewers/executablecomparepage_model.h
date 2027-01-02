#ifndef BFC_EXECUTABLECOMPAREPAGE_MODEL_H
#define BFC_EXECUTABLECOMPAREPAGE_MODEL_H

#include "executablecomparer.h"

#include <QAbstractTableModel>
#include <QMap>
#include <QString>
#include <QVector>

namespace executablecomparepage_detail {

QString text(const char* value);

struct RowItem {
    bool isGroupHeader = false;
    QString groupKey;
    QString field;
    QString leftValue;
    QString rightValue;
    bool hasLeft = false;
    bool hasRight = false;
    bool equal = true;
};

struct GroupBucket {
    QString key;
    QString title;
    QVector<RowItem> items;
    int diffCount = 0;
};

QString groupKeyFor(executablecompare::FieldGroup group);
QString formatExportDesc(const executablecompare::ExportSymbol& sym);

} // namespace executablecomparepage_detail

class ExecutableResultModel : public QAbstractTableModel {
public:
    explicit ExecutableResultModel(QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    bool isGroupHeaderRow(int row) const;
    void toggleGroupAtRow(int row);
    void expandAllGroups();
    void collapseAllGroups();
    bool expandGroupsWithDifferences();
    int totalDifferenceCount() const;
    int visibleDifferenceCount() const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;
    void refresh(const executablecompare::ExecutableCompareResult* result,
                 bool differencesOnly,
                 const QString& filterText = QString(),
                 bool ignoreTimestamp = false,
                 bool ignoreChecksum = false);

private:
    static QVariant displayValue(const executablecomparepage_detail::RowItem& row, int column);
    bool matchesItem(const executablecomparepage_detail::RowItem& item) const;
    bool isIgnoredNoiseField(const QString& field) const;
    void buildBuckets();
    void sortBuckets();
    void rebuildVisibleRows();

    const executablecompare::ExecutableCompareResult* result_;
    QString lastLeftPath_;
    QString lastRightPath_;
    bool differencesOnly_;
    bool ignoreTimestamp_ = false;
    bool ignoreChecksum_ = false;
    QString filterText_;
    QVector<executablecomparepage_detail::GroupBucket> buckets_;
    QVector<executablecomparepage_detail::RowItem> rows_;
    QMap<QString, bool> collapsedGroups_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_EXECUTABLECOMPAREPAGE_MODEL_H
