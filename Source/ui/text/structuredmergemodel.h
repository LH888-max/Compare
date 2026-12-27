#ifndef BFC_STRUCTUREDMERGEMODEL_H
#define BFC_STRUCTUREDMERGEMODEL_H

#include "structured_merge.h"

#include <QAbstractItemModel>

#include <memory>
#include <vector>

class StructuredMergeModel : public QAbstractItemModel {
public:
    explicit StructuredMergeModel(QObject* parent = nullptr);
    ~StructuredMergeModel() override;

    void setSource(const semantic::StructuredMergeResult* result, int filterMode, const QString& needle);
    void setDarkMode(bool dark);

    const semantic::MergeNode* nodeForIndex(const QModelIndex& idx) const;
    QModelIndex indexForPath(const QString& path) const;
    void collectChangedExpandIndexes(QVector<QModelIndex>* out) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    QVariant data(const QModelIndex& idx, int role) const override;

private:
    struct TreeItem {
        const semantic::MergeNode* data = nullptr;
        TreeItem* parent = nullptr;
        std::vector<std::unique_ptr<TreeItem>> children;
        int rowInParent = 0;
    };

    static bool buildFilteredTree(const semantic::MergeNode& src,
                                  TreeItem* parentItem,
                                  int filterMode,
                                  const QString& needle,
                                  bool isRoot,
                                  std::unique_ptr<TreeItem>* outItem);
    QModelIndex findPathRecursive(TreeItem* item, const QString& path) const;
    void collectExpandRec(TreeItem* item, QVector<QModelIndex>* out) const;

    std::unique_ptr<TreeItem> root_;
    bool dark_ = false;
};

#endif // BFC_STRUCTUREDMERGEMODEL_H
