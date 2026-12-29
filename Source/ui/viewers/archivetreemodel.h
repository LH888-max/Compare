#ifndef BFC_ARCHIVETREEMODEL_H
#define BFC_ARCHIVETREEMODEL_H

#include "archivecomparer.h"

#include <QAbstractItemModel>
#include <QHash>
#include <QString>
#include <QVector>

#include <vector>

class ArchiveTreeModel final : public QAbstractItemModel {
public:
    struct Node {
        int parent = -1;
        int rowInParent = 0;
        QVector<int> children;
        QString name;
        QString fullPath;
        bool isDir = false;
        int diffIndex = -1;
        archivecompare::DifferenceStatus status = archivecompare::Equal;
        bool hasDiff = false;
        bool explicitStatus = false;
        bool hasLeft = false;
        bool hasRight = false;
        quint64 leftBytes = 0;
        quint64 rightBytes = 0;
        int itemCount = 0;
        QString statusLabel;
        QString leftSizeText;
        QString rightSizeText;
        QString compText;
        QString leftTime;
        QString rightTime;
        QString methodText;
        QString pathToolTip;
    };

    explicit ArchiveTreeModel(QObject* parent = nullptr);

    void rebuild(const QVector<archivecompare::ArchiveDifference>& differences,
                 int filter,
                 const QString& needle);

    int totalNodeCount() const { return static_cast<int>(nodes_.size()); }
    QModelIndex indexForDiffIndex(int diffIdx) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    std::vector<Node> nodes_;
    QVector<int> rootChildren_;
    QHash<int, int> diffToNode_;
};

#endif // BFC_ARCHIVETREEMODEL_H
