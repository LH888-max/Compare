#ifndef BFC_SEMANTICDIFFMODEL_H
#define BFC_SEMANTICDIFFMODEL_H

#include "structuredsemantic.h"

#include <QAbstractItemModel>

#include <memory>
#include <vector>

class SemanticDiffModel : public QAbstractItemModel {
public:
    explicit SemanticDiffModel(QObject* parent = nullptr);
    ~SemanticDiffModel() override;

    void setSource(const semantic::DiffResult* result, int filterMode, const QString& needle);
    void setDarkMode(bool dark);

    const semantic::DiffNode* nodeForIndex(const QModelIndex& idx) const;
    QModelIndex indexForSteps(const QVector<semantic::PathStep>& steps) const;
    QModelIndex indexForPath(const QString& path) const;
    void collectDiffExpandIndexes(QVector<QModelIndex>* out) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    QVariant data(const QModelIndex& idx, int role) const override;

private:
    struct TreeItem {
        const semantic::DiffNode* data = nullptr;
        TreeItem* parent = nullptr;
        std::vector<std::unique_ptr<TreeItem>> children;
        int rowInParent = 0;
    };

    static bool buildFilteredTree(const semantic::DiffNode& src,
                                  TreeItem* parentItem,
                                  int filterMode,
                                  const QString& needle,
                                  bool isRoot,
                                  std::unique_ptr<TreeItem>* outItem);
    QModelIndex findStepsRecursive(TreeItem* item, const QVector<semantic::PathStep>& steps) const;
    QModelIndex findPathRecursive(TreeItem* item, const QString& path) const;
    void collectExpandRec(TreeItem* item, QVector<QModelIndex>* out) const;

    std::unique_ptr<TreeItem> root_;
    bool dark_ = false;
};

#endif // BFC_SEMANTICDIFFMODEL_H
