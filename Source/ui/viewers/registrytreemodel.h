#ifndef BFC_REGISTRYTREEMODEL_H
#define BFC_REGISTRYTREEMODEL_H

#include "registrycomparer.h"

#include <QAbstractItemModel>
#include <QHash>
#include <QString>
#include <QVector>

#include <memory>
#include <vector>

class RegistryTreeModel final : public QAbstractItemModel {
    Q_OBJECT

public:
    explicit RegistryTreeModel(QObject* parent = nullptr);
    ~RegistryTreeModel() override;

    void rebuild(const registrycompare::RegistryCompareResult* result,
                 int filterMode,
                 const QString& searchText);

    int totalNodeCount() const { return totalNodes_; }
    QModelIndex indexForIdentity(const QString& identity) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    struct Node {
        QString name;
        QString fullKeyPath;
        QString identity;
        bool isKey = true;
        bool hasEntry = false;
        registrycompare::RegistryDifference entry;
        int diffCount = 0;
        int childCount = 0;
        Node* parent = nullptr;
        int rowInParent = 0;
        std::vector<std::unique_ptr<Node>> children;
        QHash<QString, Node*> childLookup;
    };

    Node* nodeFromIndex(const QModelIndex& index) const;
    QModelIndex indexForNode(Node* node) const;

    std::unique_ptr<Node> root_;
    QHash<QString, Node*> identityMap_;
    int totalNodes_ = 0;
};

#endif // BFC_REGISTRYTREEMODEL_H
