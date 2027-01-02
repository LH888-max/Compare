#include "executablecomparepage_model.h"

#include "apptheme.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "i18n.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QSet>

#include <algorithm>

namespace executablecomparepage_detail {


QString groupKeyFor(executablecompare::FieldGroup group)
{
    switch (group) {
    case executablecompare::FieldGroup::Basic:
        return QStringLiteral("basic");
    case executablecompare::FieldGroup::PeHeader:
        return QStringLiteral("pe_header");
    case executablecompare::FieldGroup::Sections:
        return QStringLiteral("sections");
    case executablecompare::FieldGroup::Signature:
        return QStringLiteral("signature");
    case executablecompare::FieldGroup::ExportsMeta:
        return QStringLiteral("exports_meta");
    case executablecompare::FieldGroup::ImportsMeta:
        return QStringLiteral("imports_meta");
    }
    return QStringLiteral("basic");
}

QString formatExportDesc(const executablecompare::ExportSymbol& sym)
{
    QString s = QStringLiteral("#%1  0x%2")
        .arg(sym.ordinal)
        .arg(QString::number(sym.rva, 16).toUpper().rightJustified(8, QLatin1Char('0')));
    if (!sym.forwarder.isEmpty()) s += QStringLiteral(" -> ") + sym.forwarder;
    return s;
}

} // namespace executablecomparepage_detail

ExecutableResultModel::ExecutableResultModel(QObject* parent)
    : QAbstractTableModel(parent),
      result_(nullptr),
      differencesOnly_(false),
      sortColumn_(-1),
      sortOrder_(Qt::AscendingOrder)
{
}

int ExecutableResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

int ExecutableResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 4;
}

bool ExecutableResultModel::isGroupHeaderRow(int row) const
{
    return row >= 0 && row < rows_.size() && rows_.at(row).isGroupHeader;
}

void ExecutableResultModel::toggleGroupAtRow(int row)
{
    if (!isGroupHeaderRow(row)) return;
    const QString key = rows_.at(row).groupKey;
    const bool collapsed = collapsedGroups_.value(key, false);
    collapsedGroups_.insert(key, !collapsed);
    beginResetModel();
    rebuildVisibleRows();
    endResetModel();
}

void ExecutableResultModel::expandAllGroups()
{
    bool changed = false;
    for (const auto& b : buckets_) {
        if (collapsedGroups_.value(b.key, false)) {
            collapsedGroups_.insert(b.key, false);
            changed = true;
        }
    }
    if (!changed) return;
    beginResetModel();
    rebuildVisibleRows();
    endResetModel();
}

void ExecutableResultModel::collapseAllGroups()
{
    bool changed = false;
    for (const auto& b : buckets_) {
        if (!collapsedGroups_.value(b.key, false)) {
            collapsedGroups_.insert(b.key, true);
            changed = true;
        }
    }
    if (!changed) return;
    beginResetModel();
    rebuildVisibleRows();
    endResetModel();
}

bool ExecutableResultModel::expandGroupsWithDifferences()
{
    bool changed = false;
    for (const auto& b : buckets_) {
        if (b.diffCount > 0 && collapsedGroups_.value(b.key, false)) {
            collapsedGroups_.insert(b.key, false);
            changed = true;
        }
    }
    if (!changed) return false;
    beginResetModel();
    rebuildVisibleRows();
    endResetModel();
    return true;
}

int ExecutableResultModel::totalDifferenceCount() const
{
    int total = 0;
    for (const auto& bucket : buckets_) {
        total += bucket.diffCount;
    }
    return total;
}

int ExecutableResultModel::visibleDifferenceCount() const
{
    int count = 0;
    for (const auto& row : rows_) {
        if (!row.isGroupHeader && !row.equal) ++count;
    }
    return count;
}

QVariant ExecutableResultModel::data(const QModelIndex& index, int role) const
{
    if (!result_ || !index.isValid() || index.row() < 0
        || index.row() >= rows_.size() || index.column() < 0
        || index.column() >= 4) {
        return QVariant();
    }
    const auto& row = rows_.at(index.row());
    if (row.isGroupHeader) {
        const bool dark = apptheme::isAppDarkPalette();
        if (role == Qt::FontRole) {
            QFont f;
            f.setBold(true);
            return f;
        }
        if (role == Qt::BackgroundRole) {
            const apptheme::Tokens tk = apptheme::tokens(dark);
            return apptheme::blendOver(
                QColor(tk.textPrimary.red(), tk.textPrimary.green(), tk.textPrimary.blue(), dark ? 20 : 12),
                tk.surface);
        }
        if (role == Qt::UserRole) {
            return true;
        }
        if (role == Qt::UserRole + 1) {
            return false;
        }
        if (role == Qt::DecorationRole && index.column() == 0) {
            const bool collapsed = collapsedGroups_.value(row.groupKey, false);
            return apptheme::icon(collapsed ? apptheme::IconId::ChevronRight
                                            : apptheme::IconId::ChevronDown);
        }
        if (role == Qt::DisplayRole) {
            if (index.column() == 0) return row.field;
            if (index.column() == 1) return row.leftValue;
            if (index.column() == 2) return row.rightValue;
            if (index.column() == 3) return row.equal ? i18n::tr("相同")
                                                      : i18n::tr("含差异");
        }
        return QVariant();
    }
    if (role == PairedResultView::OverviewColorRole) {
        if (row.equal) return QVariant();
        const bool dark = apptheme::isAppDarkPalette();
        if (row.hasLeft && !row.hasRight) return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark).darker(dark ? 65 : 135);
        if (!row.hasLeft && row.hasRight) return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark).darker(dark ? 65 : 135);
        return apptheme::diffColor(apptheme::DiffColorRole::Different, dark).darker(dark ? 65 : 135);
    }
    if (role == Qt::BackgroundRole) {
        if (row.equal) return QVariant();
        const bool dark = apptheme::isAppDarkPalette();
        if ((index.column() == 1 && !row.hasLeft) || (index.column() == 2 && !row.hasRight)) {
            return apptheme::missingHatchBrush(dark);
        }
        if (row.hasLeft && !row.hasRight) {
            return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
        }
        if (!row.hasLeft && row.hasRight) {
            return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
        }
        return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    }
    if (role == Qt::UserRole) {
        return false;
    }
    if (role == Qt::UserRole + 1) {
        return !row.equal;
    }
    if (role == Qt::ToolTipRole && index.column() <= 2) {
        return displayValue(row, index.column());
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    return displayValue(row, index.column());
}

QVariant ExecutableResultModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {i18n::trNoop("属性"), i18n::trNoop("值"), i18n::trNoop("值"), i18n::trNoop("状态")};
    return section >= 0 && section < 4 ? i18n::tr(headers[section]) : QVariant();
}

void ExecutableResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= 4) {
        return;
    }
    beginResetModel();
    sortColumn_ = column;
    sortOrder_ = order;
    sortBuckets();
    rebuildVisibleRows();
    endResetModel();
}

void ExecutableResultModel::refresh(const executablecompare::ExecutableCompareResult* result,
                                    bool differencesOnly,
                                    const QString& filterText,
                                    bool ignoreTimestamp,
                                    bool ignoreChecksum)
{
    beginResetModel();
    const QString trimmedFilter = filterText.trimmed();
    const bool hadFilter = differencesOnly_ || !filterText_.isEmpty();
    const bool hasFilterNow = differencesOnly || !trimmedFilter.isEmpty();
    const QString newL = (result && result->ok) ? result->left.path : QString();
    const QString newR = (result && result->ok) ? result->right.path : QString();
    const bool inputsChanged = (newL != lastLeftPath_ || newR != lastRightPath_);
    result_ = result && result->ok ? result : nullptr;
    lastLeftPath_ = newL;
    lastRightPath_ = newR;
    differencesOnly_ = differencesOnly;
    ignoreTimestamp_ = ignoreTimestamp;
    ignoreChecksum_ = ignoreChecksum;
    filterText_ = trimmedFilter;
    if (inputsChanged) {
        collapsedGroups_.clear();
        sortColumn_ = -1;
    } else if (!hadFilter && hasFilterNow) {
        collapsedGroups_.clear();
    }
    buckets_.clear();
    rows_.clear();
    if (result_) {
        buildBuckets();
        if (sortColumn_ >= 0) sortBuckets();
        rebuildVisibleRows();
    }
    endResetModel();
}

QVariant ExecutableResultModel::displayValue(const executablecomparepage_detail::RowItem& row, int column)
{
    auto formatFieldValue = [&row](bool present, const QString& raw) -> QString {
        if (!present) return QString();
        if (raw.isEmpty()) return i18n::tr("(空)");
        if (row.field.contains(i18n::tr("（字节）")) || row.field.endsWith(i18n::tr("大小"))) {
            bool ok = false;
            const qint64 bytes = raw.trimmed().toLongLong(&ok);
            if (ok && bytes >= 0) {
                return QStringLiteral("%1 (%2 B)")
                    .arg(formatutils::formatBytes(bytes, formatutils::ByteUnitStyle::Short))
                    .arg(bytes);
            }
        }
        return raw;
    };
    switch (column) {
    case 0: return row.field;
    case 1: return formatFieldValue(row.hasLeft, row.leftValue);
    case 2: return formatFieldValue(row.hasRight, row.rightValue);
    case 3: return row.equal ? i18n::tr("相同")
                             : i18n::tr("不同");
    default: return QVariant();
    }
}

bool ExecutableResultModel::matchesItem(const executablecomparepage_detail::RowItem& item) const
{
    if (differencesOnly_ && item.equal) return false;
    if (!filterText_.isEmpty()) {
        if (!item.field.contains(filterText_, Qt::CaseInsensitive)
            && !item.leftValue.contains(filterText_, Qt::CaseInsensitive)
            && !item.rightValue.contains(filterText_, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}

bool ExecutableResultModel::isIgnoredNoiseField(const QString& field) const
{
    if (ignoreTimestamp_
        && (field == i18n::tr("PE 链接时间（UTC）")
            || field.contains(QStringLiteral("TimeDateStamp"), Qt::CaseInsensitive))) {
        return true;
    }
    if (ignoreChecksum_
        && (field == i18n::tr("校验和")
            || field.compare(QStringLiteral("CheckSum"), Qt::CaseInsensitive) == 0)) {
        return true;
    }
    return false;
}

void ExecutableResultModel::buildBuckets()
{
    using namespace executablecomparepage_detail;
    QMap<QString, GroupBucket> map;
    const QList<QPair<QString, QString>> fixedOrder = {
        {QStringLiteral("basic"), i18n::tr("基本信息与版本资源")},
        {QStringLiteral("pe_header"), i18n::tr("PE 头与数据目录")},
        {QStringLiteral("sections"), i18n::tr("节表（按名称对齐）")},
        {QStringLiteral("signature"), i18n::tr("数字签名")},
        {QStringLiteral("exports_meta"), i18n::tr("导出表概览")},
        {QStringLiteral("imports_meta"), i18n::tr("导入表概览")}
    };
    for (const auto& pair : fixedOrder) {
        GroupBucket b;
        b.key = pair.first;
        b.title = pair.second;
        map.insert(b.key, b);
    }

    QSet<QString> fieldSet;
    for (auto it = result_->left.fields.constBegin(); it != result_->left.fields.constEnd(); ++it) {
        fieldSet.insert(it.key());
    }
    for (auto it = result_->right.fields.constBegin(); it != result_->right.fields.constEnd(); ++it) {
        fieldSet.insert(it.key());
    }
    QStringList fields = fieldSet.values();
    fields.sort(Qt::CaseInsensitive);
    for (const QString& f : std::as_const(fields)) {
        RowItem item;
        item.field = f;
        item.hasLeft = result_->left.fields.contains(f);
        item.hasRight = result_->right.fields.contains(f);
        item.leftValue = result_->left.fields.value(f);
        item.rightValue = result_->right.fields.value(f);
        item.equal = (item.hasLeft && item.hasRight && item.leftValue == item.rightValue)
            || (item.hasLeft && item.hasRight && isIgnoredNoiseField(f));
        if (!matchesItem(item)) continue;
        const executablecompare::FieldGroup fieldGroup = result_->left.fieldGroups.contains(f)
            ? result_->left.fieldGroups.value(f)
            : result_->right.fieldGroups.value(f, executablecompare::FieldGroup::Basic);
        const QString gKey = groupKeyFor(fieldGroup);
        item.groupKey = gKey;
        GroupBucket& b = map[gKey];
        b.items.append(item);
        if (!item.equal) ++b.diffCount;
    }
    for (const auto& pair : fixedOrder) {
        const GroupBucket& b = map[pair.first];
        if (!b.items.isEmpty()) {
            const bool isLowLevel = (pair.first == QLatin1String("pe_header")
                                     || pair.first == QLatin1String("sections"));
            if (isLowLevel && !collapsedGroups_.contains(b.key)) {
                collapsedGroups_.insert(b.key, b.diffCount == 0 && filterText_.isEmpty());
            }
            buckets_.append(b);
        }
    }

    if (!result_->left.exports.isEmpty() || !result_->right.exports.isEmpty()) {
        QMap<QString, const executablecompare::ExportSymbol*> mapL;
        QMap<QString, const executablecompare::ExportSymbol*> mapR;
        QSet<QString> syms;
        for (const auto& s : result_->left.exports) { mapL.insert(s.name, &s); syms.insert(s.name); }
        for (const auto& s : result_->right.exports) { mapR.insert(s.name, &s); syms.insert(s.name); }
        QStringList sorted = syms.values();
        sorted.sort(Qt::CaseInsensitive);
        GroupBucket expBucket;
        expBucket.key = QStringLiteral("exports_list");
        expBucket.title = i18n::tr("导出符号");
        for (const QString& name : std::as_const(sorted)) {
            const auto* l = mapL.value(name, nullptr);
            const auto* r = mapR.value(name, nullptr);
            RowItem item;
            item.groupKey = expBucket.key;
            item.field = QStringLiteral("  ") + name;
            item.hasLeft = (l != nullptr);
            item.hasRight = (r != nullptr);
            item.leftValue = l ? formatExportDesc(*l) : QString();
            item.rightValue = r ? formatExportDesc(*r) : QString();
            item.equal = l && r && l->ordinal == r->ordinal && l->forwarder == r->forwarder;
            if (!matchesItem(item)) continue;
            expBucket.items.append(item);
            if (!item.equal) ++expBucket.diffCount;
        }
        if (!expBucket.items.isEmpty()) {
            if (!collapsedGroups_.contains(expBucket.key) && expBucket.items.size() > 50) {
                collapsedGroups_.insert(expBucket.key, true);
            }
            buckets_.append(std::move(expBucket));
        }
    }

    if (!result_->left.imports.isEmpty() || !result_->right.imports.isEmpty()) {
        QMap<QString, QSet<QString>> mapL, mapR;
        QMap<QString, QString> displayDll;
        for (const auto& m : result_->left.imports) {
            const QString dk = m.dllName.toLower();
            displayDll.insert(dk, m.dllName);
            for (const QString& fn : m.functions) mapL[dk].insert(fn);
        }
        for (const auto& m : result_->right.imports) {
            const QString dk = m.dllName.toLower();
            if (!displayDll.contains(dk)) displayDll.insert(dk, m.dllName);
            for (const QString& fn : m.functions) mapR[dk].insert(fn);
        }
        QStringList dllKeys = displayDll.keys();
        dllKeys.sort(Qt::CaseInsensitive);
        for (const QString& dk : std::as_const(dllKeys)) {
            const QString dll = displayDll.value(dk);
            const QSet<QString>& sL = mapL[dk];
            const QSet<QString>& sR = mapR[dk];
            QSet<QString> allFns = sL;
            allFns.unite(sR);
            QStringList fnList = allFns.values();
            fnList.sort(Qt::CaseInsensitive);
            GroupBucket impBucket;
            impBucket.key = QStringLiteral("import_") + dk;
            impBucket.title = i18n::tr("导入函数 · %1").arg(dll);
            for (const QString& fn : std::as_const(fnList)) {
                RowItem item;
                item.groupKey = impBucket.key;
                item.field = QStringLiteral("  ") + fn;
                item.hasLeft = sL.contains(fn);
                item.hasRight = sR.contains(fn);
                item.leftValue = item.hasLeft ? i18n::tr("已导入") : QString();
                item.rightValue = item.hasRight ? i18n::tr("已导入") : QString();
                item.equal = (item.hasLeft == item.hasRight);
                if (!matchesItem(item)) continue;
                impBucket.items.append(item);
                if (!item.equal) ++impBucket.diffCount;
            }
            if (!impBucket.items.isEmpty()) {
                if (!collapsedGroups_.contains(impBucket.key) && impBucket.items.size() > 50) {
                    collapsedGroups_.insert(impBucket.key, true);
                }
                buckets_.append(std::move(impBucket));
            }
        }
    }
}

void ExecutableResultModel::sortBuckets()
{
    const int col = sortColumn_;
    const Qt::SortOrder order = sortOrder_;
    if (buckets_.size() > 1) {
        std::stable_sort(buckets_.begin(), buckets_.end(),
                         [order](const executablecomparepage_detail::GroupBucket& a,
                                 const executablecomparepage_detail::GroupBucket& b) {
            const int cmp = QString::localeAwareCompare(a.title, b.title);
            return order == Qt::AscendingOrder ? (cmp < 0) : (cmp > 0);
        });
    }
    for (auto& bucket : buckets_) {
        if (bucket.items.size() <= 1) continue;
        QVector<QString> keys;
        keys.reserve(bucket.items.size());
        for (const auto& item : std::as_const(bucket.items)) {
            keys.push_back(displayValue(item, col).toString());
        }
        QVector<int> idxOrder(bucket.items.size());
        for (int i = 0; i < idxOrder.size(); ++i) idxOrder[i] = i;
        std::stable_sort(idxOrder.begin(), idxOrder.end(), [&](int a, int b) {
            const int cmp = QString::localeAwareCompare(keys.at(a), keys.at(b));
            return order == Qt::AscendingOrder ? (cmp < 0) : (cmp > 0);
        });
        QVector<executablecomparepage_detail::RowItem> sortedItems;
        sortedItems.reserve(bucket.items.size());
        for (int idx : idxOrder) sortedItems.push_back(std::move(bucket.items[idx]));
        bucket.items = std::move(sortedItems);
    }
}

void ExecutableResultModel::rebuildVisibleRows()
{
    using namespace executablecomparepage_detail;
    rows_.clear();
    const bool hasFilter = !filterText_.trimmed().isEmpty();
    for (const GroupBucket& b : std::as_const(buckets_)) {
        const bool collapsed = !hasFilter && collapsedGroups_.value(b.key, false);
        RowItem header;
        header.isGroupHeader = true;
        header.groupKey = b.key;
        header.field = i18n::tr("%1（共 %2 项%3）")
            .arg(b.title)
            .arg(b.items.size())
            .arg(b.diffCount > 0 ? i18n::tr("，差异 %1 项").arg(b.diffCount) : QString());
        header.equal = (b.diffCount == 0);
        rows_.append(header);
        if (!collapsed) {
            for (const RowItem& item : b.items) {
                rows_.append(item);
            }
        }
    }
}
