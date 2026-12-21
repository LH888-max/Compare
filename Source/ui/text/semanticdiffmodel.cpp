#include "semanticdiffmodel.h"

#include <QBrush>
#include <QColor>

namespace {

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

bool matchesFilter(const semantic::DiffNode& node, int filterMode)
{
    switch (filterMode) {
    case 0: return true;
    case 1: return node.status != semantic::DiffStatus::Equal;
    case 2: return node.status == semantic::DiffStatus::LeftOnly;
    case 3: return node.status == semantic::DiffStatus::RightOnly;
    case 4: return node.status == semantic::DiffStatus::Equal;
    default: return true;
    }
}

bool selfMatchesSearch(const semantic::DiffNode& node, const QString& needle)
{
    if (needle.isEmpty()) return true;
    return node.key.contains(needle, Qt::CaseInsensitive)
        || node.path.contains(needle, Qt::CaseInsensitive)
        || node.leftValue.contains(needle, Qt::CaseInsensitive)
        || node.rightValue.contains(needle, Qt::CaseInsensitive);
}

} // namespace

SemanticDiffModel::SemanticDiffModel(QObject* parent)
    : QAbstractItemModel(parent)
{
}

SemanticDiffModel::~SemanticDiffModel() = default;

bool SemanticDiffModel::buildFilteredTree(const semantic::DiffNode& src,
                                          TreeItem* parentItem,
                                          int filterMode,
                                          const QString& needle,
                                          bool isRoot,
                                          std::unique_ptr<TreeItem>* outItem)
{
    auto item = std::make_unique<TreeItem>();
    item->data = &src;
    item->parent = parentItem;

    const bool selfSearch = selfMatchesSearch(src, needle);
    bool anyChildKept = false;
    for (const semantic::DiffNode& child : src.children) {
        std::unique_ptr<TreeItem> childItem;
        if (buildFilteredTree(child, item.get(), filterMode, needle, false, &childItem)) {
            childItem->rowInParent = static_cast<int>(item->children.size());
            item->children.push_back(std::move(childItem));
            anyChildKept = true;
        }
    }

    const bool keepStatus = matchesFilter(src, filterMode);
    const bool keep = isRoot || anyChildKept || (keepStatus && selfSearch);
    if (!keep) return false;
    *outItem = std::move(item);
    return true;
}

void SemanticDiffModel::setSource(const semantic::DiffResult* result, int filterMode, const QString& needle)
{
    beginResetModel();
    root_.reset();
    if (result && result->ok) {
        std::unique_ptr<TreeItem> built;
        if (buildFilteredTree(result->root, nullptr, filterMode, needle.trimmed(), true, &built)) {
            root_ = std::move(built);
        }
    }
    endResetModel();
}

void SemanticDiffModel::setDarkMode(bool dark)
{
    if (dark_ == dark) return;
    dark_ = dark;
    if (root_) {
        auto emitAll = [&](auto&& self, const QModelIndex& parent) -> void {
            const int rows = rowCount(parent);
            if (rows <= 0) return;
            emit dataChanged(index(0, 0, parent), index(rows - 1, 4, parent),
                             {Qt::BackgroundRole, Qt::ForegroundRole});
            for (int r = 0; r < rows; ++r) {
                self(self, index(r, 0, parent));
            }
        };
        emitAll(emitAll, QModelIndex());
    }
}

const semantic::DiffNode* SemanticDiffModel::nodeForIndex(const QModelIndex& idx) const
{
    if (!idx.isValid()) return nullptr;
    auto* item = static_cast<const TreeItem*>(idx.internalPointer());
    return item ? item->data : nullptr;
}

QModelIndex SemanticDiffModel::indexForSteps(const QVector<semantic::PathStep>& steps) const
{
    if (!root_) return QModelIndex();
    return findStepsRecursive(root_.get(), steps);
}

QModelIndex SemanticDiffModel::indexForPath(const QString& path) const
{
    if (!root_) return QModelIndex();
    return findPathRecursive(root_.get(), path);
}

void SemanticDiffModel::collectDiffExpandIndexes(QVector<QModelIndex>* out) const
{
    if (!root_ || !out) return;
    collectExpandRec(root_.get(), out);
}

QModelIndex SemanticDiffModel::index(int row, int column, const QModelIndex& parent) const
{
    if (!root_ || row < 0 || column < 0 || column >= 5) return QModelIndex();
    if (!parent.isValid()) {
        return row == 0 ? createIndex(0, column, root_.get()) : QModelIndex();
    }
    auto* pItem = static_cast<TreeItem*>(parent.internalPointer());
    if (!pItem || row >= static_cast<int>(pItem->children.size())) return QModelIndex();
    return createIndex(row, column, pItem->children.at(static_cast<size_t>(row)).get());
}

QModelIndex SemanticDiffModel::parent(const QModelIndex& child) const
{
    if (!child.isValid() || !root_) return QModelIndex();
    auto* item = static_cast<TreeItem*>(child.internalPointer());
    if (!item || !item->parent) return QModelIndex();
    TreeItem* p = item->parent;
    return createIndex(p->rowInParent, 0, p);
}

int SemanticDiffModel::rowCount(const QModelIndex& parent) const
{
    if (!root_) return 0;
    if (!parent.isValid()) return 1;
    auto* item = static_cast<TreeItem*>(parent.internalPointer());
    return item ? static_cast<int>(item->children.size()) : 0;
}

int SemanticDiffModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return 5;
}

QVariant SemanticDiffModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
    switch (section) {
    case 0: return zh("节点");
    case 1: return zh("状态");
    case 2: return zh("左侧值");
    case 3: return zh("右侧值");
    case 4: return zh("类型");
    default: return QVariant();
    }
}

QVariant SemanticDiffModel::data(const QModelIndex& idx, int role) const
{
    if (!idx.isValid()) return QVariant();
    auto* item = static_cast<TreeItem*>(idx.internalPointer());
    if (!item || !item->data) return QVariant();
    const semantic::DiffNode& n = *item->data;

    if (role == Qt::DisplayRole) {
        switch (idx.column()) {
        case 0:
            if (!n.children.isEmpty() && n.leafDiffCount > 0) {
                return QStringLiteral("%1  (%2)").arg(n.key).arg(n.leafDiffCount);
            }
            return n.key;
        case 1: return semantic::statusLabel(n.status);
        case 2: return n.leftValue;
        case 3: return n.rightValue;
        case 4: return n.displayType;
        default: return QVariant();
        }
    }
    if (role == Qt::ToolTipRole) {
        if (idx.column() == 0) return n.path;
        if (idx.column() == 2) return n.leftValue;
        if (idx.column() == 3) return n.rightValue;
    }
    if (role == Qt::TextAlignmentRole) {
        if (idx.column() == 1 || idx.column() == 4) {
            return static_cast<int>(Qt::AlignCenter);
        }
    }
    if (role == Qt::BackgroundRole) {
        switch (n.status) {
        case semantic::DiffStatus::Modified:
            return QBrush(dark_ ? QColor(88, 66, 24, 150) : QColor(255, 244, 206));
        case semantic::DiffStatus::LeftOnly:
            return QBrush(dark_ ? QColor(96, 40, 44, 150) : QColor(255, 232, 232));
        case semantic::DiffStatus::RightOnly:
            return QBrush(dark_ ? QColor(30, 82, 56, 150) : QColor(229, 247, 234));
        case semantic::DiffStatus::Equal:
            return QVariant();
        }
    }
    if (role == Qt::ForegroundRole) {
        if (idx.column() == 1) {
            switch (n.status) {
            case semantic::DiffStatus::Modified:
                return QBrush(dark_ ? QColor(255, 204, 102) : QColor(153, 84, 0));
            case semantic::DiffStatus::LeftOnly:
                return QBrush(dark_ ? QColor(255, 138, 138) : QColor(180, 35, 24));
            case semantic::DiffStatus::RightOnly:
                return QBrush(dark_ ? QColor(126, 231, 135) : QColor(24, 121, 78));
            case semantic::DiffStatus::Equal:
                return QBrush(dark_ ? QColor(150, 156, 165) : QColor(115, 122, 132));
            }
        }
        if (n.status == semantic::DiffStatus::Equal && idx.column() == 4) {
            return QBrush(dark_ ? QColor(150, 156, 165) : QColor(115, 122, 132));
        }
    }
    return QVariant();
}

QModelIndex SemanticDiffModel::findStepsRecursive(TreeItem* item, const QVector<semantic::PathStep>& steps) const
{
    if (!item || !item->data) return QModelIndex();
    if (semantic::stepsEqual(item->data->steps, steps)) {
        return createIndex(item->rowInParent, 0, item);
    }
    for (const auto& ch : item->children) {
        const QModelIndex hit = findStepsRecursive(ch.get(), steps);
        if (hit.isValid()) return hit;
    }
    return QModelIndex();
}

QModelIndex SemanticDiffModel::findPathRecursive(TreeItem* item, const QString& path) const
{
    if (!item || !item->data) return QModelIndex();
    if (item->data->path == path) {
        return createIndex(item->rowInParent, 0, item);
    }
    for (const auto& ch : item->children) {
        const QModelIndex hit = findPathRecursive(ch.get(), path);
        if (hit.isValid()) return hit;
    }
    return QModelIndex();
}

void SemanticDiffModel::collectExpandRec(TreeItem* item, QVector<QModelIndex>* out) const
{
    if (!item || !item->data) return;
    if (item->data->status != semantic::DiffStatus::Equal && !item->children.empty()) {
        out->append(createIndex(item->rowInParent, 0, item));
        for (const auto& ch : item->children) {
            collectExpandRec(ch.get(), out);
        }
    }
}
