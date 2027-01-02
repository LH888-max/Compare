#include "registrytreemodel.h"
#include "registrycomparepage_model.h"

#include "apptheme.h"
#include "i18n.h"

#include <QBrush>
#include <QFont>

#include <algorithm>

RegistryTreeModel::RegistryTreeModel(QObject* parent)
    : QAbstractItemModel(parent),
      root_(std::make_unique<Node>())
{
}

RegistryTreeModel::~RegistryTreeModel() = default;

RegistryTreeModel::Node* RegistryTreeModel::nodeFromIndex(const QModelIndex& index) const
{
    if (!index.isValid()) return root_.get();
    return static_cast<Node*>(index.internalPointer());
}

QModelIndex RegistryTreeModel::indexForNode(Node* node) const
{
    if (!node || node == root_.get()) return {};
    return createIndex(node->rowInParent, 0, node);
}

QModelIndex RegistryTreeModel::indexForIdentity(const QString& identity) const
{
    Node* node = identityMap_.value(identity, nullptr);
    return indexForNode(node);
}

void RegistryTreeModel::rebuild(const registrycompare::RegistryCompareResult* result,
                                int filterMode,
                                const QString& searchText)
{
    beginResetModel();
    root_ = std::make_unique<Node>();
    identityMap_.clear();
    totalNodes_ = 0;

    if (!result || !result->ok) {
        endResetModel();
        return;
    }

    const QString needle = searchText.trimmed();
    auto matches = [&needle](const registrycompare::RegistryDifference& d) {
        if (needle.isEmpty()) return true;
        return d.identity.contains(needle, Qt::CaseInsensitive)
            || d.keyPath.contains(needle, Qt::CaseInsensitive)
            || d.valueName.contains(needle, Qt::CaseInsensitive)
            || d.valueA.contains(needle, Qt::CaseInsensitive)
            || d.valueB.contains(needle, Qt::CaseInsensitive);
    };

    QVector<const registrycompare::RegistryDifference*> items;
    if (filterMode == 0 || filterMode == 1) {
        for (const auto& d : result->differences) {
            if (matches(d)) items.append(&d);
        }
    }
    if (filterMode == 0 || filterMode == 2) {
        for (const auto& e : result->equalEntries) {
            if (matches(e)) items.append(&e);
        }
    }

    auto ensureKeyNode = [&](const QString& keyPath) -> Node* {
        const QStringList segs = keyPath.split(QLatin1Char('\\'), Qt::SkipEmptyParts);
        Node* cur = root_.get();
        QString acc;
        for (const QString& seg : segs) {
            acc = acc.isEmpty() ? seg : (acc + QLatin1Char('\\') + seg);
            const QString lookup = QStringLiteral("K|") + seg.toLower();
            Node* next = cur->childLookup.value(lookup, nullptr);
            if (!next) {
                auto created = std::make_unique<Node>();
                created->name = seg;
                created->fullKeyPath = acc;
                created->isKey = true;
                created->parent = cur;
                next = created.get();
                cur->childLookup.insert(lookup, next);
                cur->children.push_back(std::move(created));
                ++totalNodes_;
            }
            cur = next;
        }
        return cur;
    };

    for (const auto* d : items) {
        const QString keyPath = !d->keyPath.isEmpty()
            ? d->keyPath
            : (d->identity.size() > 2 ? d->identity.mid(2) : d->identity);
        Node* keyNode = ensureKeyNode(keyPath);
        const bool isKeyOnly = d->identity.startsWith(QStringLiteral("K:"));
        const bool isDiff = (d->kind != registrycompare::Equal);
        if (isKeyOnly) {
            keyNode->identity = d->identity;
            keyNode->hasEntry = true;
            keyNode->entry = *d;
            identityMap_.insert(d->identity, keyNode);
            if (isDiff) {
                for (Node* p = keyNode; p && p != root_.get(); p = p->parent) {
                    ++p->diffCount;
                }
            }
        } else {
            const QString valLabel = d->identity.startsWith(QStringLiteral("D:"))
                ? i18n::tr("（默认值）")
                : d->valueName;
            auto leaf = std::make_unique<Node>();
            leaf->name = valLabel;
            leaf->fullKeyPath = keyPath + QLatin1Char('\\') + valLabel;
            leaf->identity = d->identity;
            leaf->isKey = false;
            leaf->hasEntry = true;
            leaf->entry = *d;
            leaf->parent = keyNode;
            Node* leafPtr = leaf.get();
            keyNode->children.push_back(std::move(leaf));
            identityMap_.insert(d->identity, leafPtr);
            ++totalNodes_;
            for (Node* p = keyNode; p && p != root_.get(); p = p->parent) {
                ++p->childCount;
                if (isDiff) ++p->diffCount;
            }
        }
    }

    // Sort children: subkeys before values, case-insensitive alphabetical within each group.
    std::function<void(Node*)> sortRecursive = [&](Node* node) {
        std::sort(node->children.begin(), node->children.end(),
                  [](const std::unique_ptr<Node>& a, const std::unique_ptr<Node>& b) {
                      if (a->isKey != b->isKey) return a->isKey;
                      return QString::localeAwareCompare(a->name, b->name) < 0;
                  });
        for (size_t i = 0; i < node->children.size(); ++i) {
            node->children[i]->rowInParent = static_cast<int>(i);
            sortRecursive(node->children[i].get());
        }
    };
    sortRecursive(root_.get());
    endResetModel();
}

QModelIndex RegistryTreeModel::index(int row, int column, const QModelIndex& parent) const
{
    if (row < 0 || column < 0 || column >= 6) return {};
    Node* parentNode = nodeFromIndex(parent);
    if (!parentNode || static_cast<size_t>(row) >= parentNode->children.size()) return {};
    return createIndex(row, column, parentNode->children.at(static_cast<size_t>(row)).get());
}

QModelIndex RegistryTreeModel::parent(const QModelIndex& child) const
{
    if (!child.isValid()) return {};
    Node* node = static_cast<Node*>(child.internalPointer());
    if (!node || !node->parent || node->parent == root_.get()) return {};
    return createIndex(node->parent->rowInParent, 0, node->parent);
}

int RegistryTreeModel::rowCount(const QModelIndex& parent) const
{
    if (parent.column() > 0) return 0;
    Node* parentNode = nodeFromIndex(parent);
    return parentNode ? static_cast<int>(parentNode->children.size()) : 0;
}

int RegistryTreeModel::columnCount(const QModelIndex&) const
{
    return 6;
}

QVariant RegistryTreeModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() < 0 || index.column() >= 6) return {};
    Node* node = static_cast<Node*>(index.internalPointer());
    if (!node || node == root_.get()) return {};

    if (role == Qt::UserRole) return node->identity;
    if (role == Qt::UserRole + 1) return node->fullKeyPath;
    if (role == Qt::UserRole + 2) return node->isKey;

    if (role == Qt::DecorationRole && index.column() == 0) {
        return apptheme::icon(node->isKey ? apptheme::IconId::FolderCompare : apptheme::IconId::File);
    }

    if (role == Qt::FontRole) {
        if (node->isKey && index.column() == 0) {
            QFont f;
            f.setBold(true);
            return f;
        }
        if (node->hasEntry && node->entry.kind == registrycompare::Modified) {
            const bool typeChanged = node->entry.typeA != node->entry.typeB;
            const bool valChanged = node->entry.valueA != node->entry.valueB;
            if ((typeChanged && (index.column() == 2 || index.column() == 4))
                || (valChanged && (index.column() == 3 || index.column() == 5))) {
                QFont f;
                f.setBold(true);
                return f;
            }
        }
    }

    if (role == Qt::BackgroundRole) {
        const bool dark = apptheme::isAppDarkPalette();
        if (node->hasEntry && node->entry.kind != registrycompare::Equal) {
            const auto k = node->entry.kind;
            if ((k == registrycompare::RightOnly && (index.column() == 2 || index.column() == 3))
                || (k == registrycompare::LeftOnly && (index.column() == 4 || index.column() == 5))) {
                return apptheme::missingHatchBrush(dark);
            }
            if (k == registrycompare::LeftOnly) {
                return QBrush(apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark));
            }
            if (k == registrycompare::RightOnly) {
                return QBrush(apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark));
            }
            return QBrush(apptheme::diffColor(apptheme::DiffColorRole::Different, dark));
        }
        if (node->isKey && node->diffCount > 0) {
            const apptheme::Tokens tk = apptheme::tokens(dark);
            const QColor accent = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
            return QBrush(apptheme::blendOver(QColor(accent.red(), accent.green(), accent.blue(), dark ? 34 : 22), tk.surface));
        }
        return {};
    }

    if (role == Qt::ToolTipRole) {
        if (index.column() == 0) return node->fullKeyPath;
        if (node->hasEntry) {
            if (index.column() == 3) return registrycomparepage_detail::displayValueData(node->entry.typeA, node->entry.valueA);
            if (index.column() == 5) return registrycomparepage_detail::displayValueData(node->entry.typeB, node->entry.valueB);
        }
        return {};
    }

    if (role != Qt::DisplayRole) return {};
    switch (index.column()) {
    case 0: return node->name;
    case 1:
        if (node->hasEntry) {
            if (node->isKey && node->diffCount > 0 && node->entry.kind == registrycompare::Equal) {
                return i18n::tr("含 %1 项差异").arg(node->diffCount);
            }
            return registrycomparepage_detail::registryFieldStatus(node->entry);
        }
        return node->diffCount > 0
            ? i18n::tr("含 %1 项差异").arg(node->diffCount)
            : i18n::tr("相同");
    case 2: return node->hasEntry ? node->entry.typeA : QString();
    case 3: return node->hasEntry ? registrycomparepage_detail::displayValueData(node->entry.typeA, node->entry.valueA) : QString();
    case 4: return node->hasEntry ? node->entry.typeB : QString();
    case 5: return node->hasEntry ? registrycomparepage_detail::displayValueData(node->entry.typeB, node->entry.valueB) : QString();
    default: return {};
    }
}

QVariant RegistryTreeModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    static const char* kHeaders[6] = {
        i18n::trNoop("键 / 值名"), i18n::trNoop("状态"),
        i18n::trNoop("左侧类型"), i18n::trNoop("左侧数据"),
        i18n::trNoop("右侧类型"), i18n::trNoop("右侧数据")
    };
    return (section >= 0 && section < 6) ? i18n::tr(kHeaders[section]) : QVariant();
}
