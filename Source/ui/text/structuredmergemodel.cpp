#include "structuredmergemodel.h"
#include "apptheme_tokens.h"
#include "i18n.h"

#include <QBrush>
#include <QColor>

namespace {


bool matchesFilter(const semantic::MergeNode& node, int filterMode)
{
    switch (filterMode) {
    case 0: return true;
    case 1: return node.status == semantic::MergeNodeStatus::Conflict;
    case 2: return node.status != semantic::MergeNodeStatus::Unchanged;
    case 3:
        return node.status == semantic::MergeNodeStatus::AutoLeft
            || node.status == semantic::MergeNodeStatus::AutoRight
            || node.status == semantic::MergeNodeStatus::AutoBothSame;
    case 4: return node.status == semantic::MergeNodeStatus::Resolved;
    default: return true;
    }
}

bool selfMatchesSearch(const semantic::MergeNode& node, const QString& needle)
{
    if (needle.isEmpty()) return true;
    return node.key.contains(needle, Qt::CaseInsensitive)
        || node.path.contains(needle, Qt::CaseInsensitive)
        || node.baseSummary.contains(needle, Qt::CaseInsensitive)
        || node.leftSummary.contains(needle, Qt::CaseInsensitive)
        || node.rightSummary.contains(needle, Qt::CaseInsensitive)
        || node.mergedSummary.contains(needle, Qt::CaseInsensitive);
}

} // namespace

StructuredMergeModel::StructuredMergeModel(QObject* parent)
    : QAbstractItemModel(parent)
{
}

StructuredMergeModel::~StructuredMergeModel() = default;

bool StructuredMergeModel::buildFilteredTree(const semantic::MergeNode& src,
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
    for (const semantic::MergeNode& child : src.children) {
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

void StructuredMergeModel::setSource(const semantic::StructuredMergeResult* result,
                                     int filterMode,
                                     const QString& needle)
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

void StructuredMergeModel::setDarkMode(bool dark)
{
    if (dark_ == dark) return;
    dark_ = dark;
    if (root_) {
        auto emitAll = [&](auto&& self, const QModelIndex& parent) -> void {
            const int rows = rowCount(parent);
            if (rows <= 0) return;
            emit dataChanged(index(0, 0, parent), index(rows - 1, 5, parent),
                             {Qt::BackgroundRole, Qt::ForegroundRole});
            for (int r = 0; r < rows; ++r) {
                self(self, index(r, 0, parent));
            }
        };
        emitAll(emitAll, QModelIndex());
    }
}

const semantic::MergeNode* StructuredMergeModel::nodeForIndex(const QModelIndex& idx) const
{
    if (!idx.isValid()) return nullptr;
    auto* item = static_cast<const TreeItem*>(idx.internalPointer());
    return item ? item->data : nullptr;
}

QModelIndex StructuredMergeModel::indexForPath(const QString& path) const
{
    if (!root_) return QModelIndex();
    return findPathRecursive(root_.get(), path);
}

void StructuredMergeModel::collectChangedExpandIndexes(QVector<QModelIndex>* out) const
{
    if (!root_ || !out) return;
    collectExpandRec(root_.get(), out);
}

QModelIndex StructuredMergeModel::index(int row, int column, const QModelIndex& parent) const
{
    if (!root_ || row < 0 || column < 0 || column >= 6) return QModelIndex();
    if (!parent.isValid()) {
        return row == 0 ? createIndex(0, column, root_.get()) : QModelIndex();
    }
    auto* pItem = static_cast<TreeItem*>(parent.internalPointer());
    if (!pItem || row >= static_cast<int>(pItem->children.size())) return QModelIndex();
    return createIndex(row, column, pItem->children.at(static_cast<size_t>(row)).get());
}

QModelIndex StructuredMergeModel::parent(const QModelIndex& child) const
{
    if (!child.isValid() || !root_) return QModelIndex();
    auto* item = static_cast<TreeItem*>(child.internalPointer());
    if (!item || !item->parent) return QModelIndex();
    TreeItem* p = item->parent;
    return createIndex(p->rowInParent, 0, p);
}

int StructuredMergeModel::rowCount(const QModelIndex& parent) const
{
    if (!root_) return 0;
    if (!parent.isValid()) return 1;
    auto* item = static_cast<TreeItem*>(parent.internalPointer());
    return item ? static_cast<int>(item->children.size()) : 0;
}

int StructuredMergeModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return 6;
}

QVariant StructuredMergeModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
    switch (section) {
    case 0: return i18n::tr("节点");
    case 1: return i18n::tr("状态");
    case 2: return i18n::tr("基准 (B)");
    case 3: return i18n::tr("左侧 (L)");
    case 4: return i18n::tr("右侧 (R)");
    case 5: return i18n::tr("合并结果");
    default: return QVariant();
    }
}

QVariant StructuredMergeModel::data(const QModelIndex& idx, int role) const
{
    if (!idx.isValid()) return QVariant();
    auto* item = static_cast<TreeItem*>(idx.internalPointer());
    if (!item || !item->data) return QVariant();
    const semantic::MergeNode& n = *item->data;

    if (role == Qt::DisplayRole) {
        switch (idx.column()) {
        case 0:
            if (n.isContainer && n.conflictCount > 0) {
                return i18n::tr("%1  (%2 冲突)").arg(n.key).arg(n.conflictCount);
            }
            if (n.isContainer && n.autoMergedCount > 0) {
                return i18n::tr("%1  (%2 变更)").arg(n.key).arg(n.autoMergedCount);
            }
            return n.key;
        case 1:
            return n.status == semantic::MergeNodeStatus::Resolved
                ? i18n::tr("已解·%1").arg(semantic::mergeChoiceLabel(n.choice))
                : semantic::mergeNodeStatusLabel(n.status);
        case 2: return n.baseSummary;
        case 3: return n.leftSummary;
        case 4: return n.rightSummary;
        case 5: return n.isContainer ? n.displayType : n.mergedSummary;
        default: return QVariant();
        }
    }
    if (role == Qt::ToolTipRole) {
        if (idx.column() == 0) {
            return n.conflictReason.isEmpty() ? n.path : (n.path + QLatin1Char('\n') + n.conflictReason);
        }
        if (idx.column() == 1 && !n.conflictReason.isEmpty()) return n.conflictReason;
        if (idx.column() == 2) return n.baseSummary;
        if (idx.column() == 3) return n.leftSummary;
        if (idx.column() == 4) return n.rightSummary;
        if (idx.column() == 5) return n.mergedSummary;
    }
    if (role == Qt::TextAlignmentRole && idx.column() == 1) {
        return static_cast<int>(Qt::AlignCenter);
    }
    if (role == Qt::BackgroundRole) {
        const apptheme::Tokens tk = apptheme::tokens(dark_);
        auto tint = [&](const QColor& c) {
            return QBrush(apptheme::blendOver(QColor(c.red(), c.green(), c.blue(), dark_ ? 64 : 34), tk.surface));
        };
        switch (n.status) {
        case semantic::MergeNodeStatus::Conflict:
            return tint(tk.danger);
        case semantic::MergeNodeStatus::AutoLeft:
        case semantic::MergeNodeStatus::AutoRight:
            return tint(tk.warning);
        case semantic::MergeNodeStatus::AutoBothSame:
        case semantic::MergeNodeStatus::Resolved:
            return tint(tk.success);
        case semantic::MergeNodeStatus::Unchanged:
            return QVariant();
        }
    }
    if (role == Qt::ForegroundRole) {
        const apptheme::Tokens tk = apptheme::tokens(dark_);
        if (idx.column() == 1) {
            switch (n.status) {
            case semantic::MergeNodeStatus::Conflict:     return QBrush(tk.dangerText);
            case semantic::MergeNodeStatus::AutoLeft:
            case semantic::MergeNodeStatus::AutoRight:    return QBrush(tk.warning);
            case semantic::MergeNodeStatus::AutoBothSame:
            case semantic::MergeNodeStatus::Resolved:     return QBrush(tk.success);
            case semantic::MergeNodeStatus::Unchanged:    return QBrush(tk.textMuted);
            }
        }
    }
    return QVariant();
}

QModelIndex StructuredMergeModel::findPathRecursive(TreeItem* item, const QString& path) const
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

void StructuredMergeModel::collectExpandRec(TreeItem* item, QVector<QModelIndex>* out) const
{
    if (!item || !item->data) return;
    if (item->data->isContainer && item->data->status != semantic::MergeNodeStatus::Unchanged) {
        out->append(createIndex(item->rowInParent, 0, item));
        for (const auto& ch : item->children) {
            collectExpandRec(ch.get(), out);
        }
    }
}
