#ifndef TABLEGRIDMODEL_H
#define TABLEGRIDMODEL_H

#include "tablecomparer.h"
#include "tabledirtybuffer.h"

#include <QAbstractTableModel>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

struct TableGridDataset {
    struct RowRef {
        bool isEqual = false;
        int index = 0;
    };

    std::shared_ptr<tablecompare::TableTextArena> arena;
    std::shared_ptr<TableDirtyBuffer> dirtyBuffer;
    QVector<tablecompare::TableDifference> differences;
    QVector<tablecompare::TableDifference> equalRows;
    QStringList headerA;
    QStringList headerB;
    QVector<int> rightColumnOrder;
    QSet<int> ignoredColumns;
    QSet<int> unimportantColumns;
    int dataColumnCount = 0;
    bool leftEditable = false;
    bool rightEditable = false;
    bool highlightNullToken = false;
    bool ignoreMinorDifferences = false;
    bool busy = false;
    int filter = 0;
    QString searchText;
    int sortSection = -1; // -1 natural order, 0 row number, >=1 dataCol + 1
    Qt::SortOrder sortOrder = Qt::AscendingOrder;
    bool sortByRightSide = false;
    QVector<RowRef> rows;

    const tablecompare::TableDifference* rowAt(int visualRow) const;
    std::optional<RowRef> rowRefAt(int visualRow) const;
    bool isEffectiveEqual(const tablecompare::TableDifference& diff) const;
    int physicalColumn(int logicalCol, bool rightSide) const;
    QString headerFor(int logicalCol, bool rightSide) const;
    QString cellValue(const tablecompare::TableDifference& diff,
                      int logicalCol,
                      bool rightSide) const;
    QString cellValueForRef(const RowRef& ref,
                            int logicalCol,
                            bool rightSide) const;
    bool isSideMissingForRef(const RowRef& ref, bool rightSide) const;
    bool isSideRowDeletedForRef(const RowRef& ref, bool rightSide) const;
    bool isCellTruncated(const tablecompare::TableDifference& diff,
                         int logicalCol,
                         bool rightSide) const;
    bool isSideCellEditable(const tablecompare::TableDifference& diff,
                            int logicalCol,
                            bool rightSide) const;
    bool isSideCellEditableForRef(const RowRef& ref,
                                  int logicalCol,
                                  bool rightSide) const;
    int totalRowsForMode() const;
    void rebuildRows();
};

class TableGridModel : public QAbstractTableModel {
    Q_OBJECT

public:
    static constexpr int MinorDiffRole = Qt::UserRole + 2;
    static constexpr int UnimportantColumnRole = Qt::UserRole + 3;
    static constexpr int DirtyCellRole = Qt::UserRole + 4;
    static constexpr int CounterpartTextRole = Qt::UserRole + 5;
    static constexpr int IsDiffCellRole = Qt::UserRole + 6;
    static constexpr int IsRightSideRole = Qt::UserRole + 7;

    TableGridModel(std::shared_ptr<TableGridDataset> dataset,
                   bool rightSide,
                   QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index,
                 const QVariant& value,
                 int role = Qt::EditRole) override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    void beginReset();
    void endReset();
    void notifyAllDataChanged();
    bool isRightSide() const { return rightSide_; }

signals:
    void cellEditRequested(bool rightSide,
                           int visualRow,
                           int dataCol,
                           const QString& newValue);

private:
    std::shared_ptr<TableGridDataset> dataset_;
    bool rightSide_;
};

#endif // TABLEGRIDMODEL_H
