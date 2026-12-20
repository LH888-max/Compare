#ifndef BFC_EXECUTABLECOMPAREDIALOG_MODEL_H
#define BFC_EXECUTABLECOMPAREDIALOG_MODEL_H

#include "apptheme.h"
#include "executablecomparer.h"
#include "pairedresultview.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QMap>
#include <QPalette>
#include <QSet>
#include <QVector>

#include <algorithm>

namespace executablecomparedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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

inline QString classifyFieldGroup(const QString& field)
{
    if (field.startsWith(text("节 ["))) return QStringLiteral("sections");
    if (field.startsWith(text("数据目录"))
        || field.startsWith(text("PE "))
        || field == text("节数量")
        || field == text("入口点")
        || field == text("镜像大小（字节）")
        || field == text("头部大小（字节）")
        || field == text("校验和")
        || field == text("节对齐")
        || field == text("文件对齐")
        || field == text("镜像基址")) {
        return QStringLiteral("pe_header");
    }
    if (field == text("数字签名") || field.startsWith(text("签名者"))
        || field == text("颁发者") || field.startsWith(text("证书"))
        || field.startsWith(text("有效期")) || field == text("摘要算法")) {
        return QStringLiteral("signature");
    }
    if (field.startsWith(text("导出"))) return QStringLiteral("exports_meta");
    if (field.startsWith(text("导入"))) return QStringLiteral("imports_meta");
    return QStringLiteral("basic");
}

inline QString formatExportDesc(const executablecompare::ExportSymbol& sym)
{
    QString s = QStringLiteral("#%1  0x%2")
        .arg(sym.ordinal)
        .arg(QString::number(sym.rva, 16).toUpper().rightJustified(8, QLatin1Char('0')));
    if (!sym.forwarder.isEmpty()) s += QStringLiteral(" -> ") + sym.forwarder;
    return s;
}

} // namespace executablecomparedialog_detail

class ExecutableResultModel : public QAbstractTableModel {
public:
    explicit ExecutableResultModel(QObject* parent)
        : QAbstractTableModel(parent), result_(nullptr), differencesOnly_(false),
          sortColumn_(-1), sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 4;
    }

    bool isGroupHeaderRow(int row) const
    {
        return row >= 0 && row < rows_.size() && rows_.at(row).isGroupHeader;
    }

    void toggleGroupAtRow(int row)
    {
        if (!isGroupHeaderRow(row)) return;
        const QString key = rows_.at(row).groupKey;
        const bool collapsed = collapsedGroups_.value(key, false);
        collapsedGroups_.insert(key, !collapsed);
        beginResetModel();
        rebuildVisibleRows();
        endResetModel();
    }

    int totalDifferenceCount() const
    {
        int total = 0;
        for (const auto& bucket : buckets_) {
            total += bucket.diffCount;
        }
        return total;
    }

    int visibleDifferenceCount() const
    {
        int count = 0;
        for (const auto& row : rows_) {
            if (!row.isGroupHeader && !row.equal) ++count;
        }
        return count;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!result_ || !index.isValid() || index.row() < 0
            || index.row() >= rows_.size() || index.column() < 0
            || index.column() >= 4) {
            return QVariant();
        }
        const auto& row = rows_.at(index.row());
        if (row.isGroupHeader) {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if (role == Qt::FontRole) {
                QFont f;
                f.setBold(true);
                return f;
            }
            if (role == Qt::BackgroundRole) {
                return dark ? QColor(34, 42, 56) : QColor(238, 242, 248);
            }
            if (role == Qt::UserRole + 1) {
                return false;
            }
            if (role == Qt::DisplayRole) {
                if (index.column() == 0) return row.field;
                if (index.column() == 1) return row.leftValue;
                if (index.column() == 2) return row.rightValue;
                if (index.column() == 3) return row.equal ? executablecomparedialog_detail::text("相同")
                                                          : executablecomparedialog_detail::text("含差异");
            }
            return QVariant();
        }
        if (role == PairedResultView::OverviewColorRole) {
            if (row.equal) return QVariant();
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if (row.hasLeft && !row.hasRight) return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark).darker(dark ? 65 : 135);
            if (!row.hasLeft && row.hasRight) return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark).darker(dark ? 65 : 135);
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark).darker(dark ? 65 : 135);
        }
        if (role == Qt::BackgroundRole) {
            if (row.equal) return QVariant();
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if ((index.column() == 1 && !row.hasLeft) || (index.column() == 2 && !row.hasRight)) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (row.hasLeft && !row.hasRight) {
                return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
            }
            if (!row.hasLeft && row.hasRight) {
                return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
            }
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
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

    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {"属性", "值", "值", "状态"};
        return section >= 0 && section < 4 ? executablecomparedialog_detail::text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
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

    void refresh(const executablecompare::ExecutableCompareResult* result,
                 bool differencesOnly,
                 const QString& filterText = QString())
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

private:
    static QVariant displayValue(const executablecomparedialog_detail::RowItem& row, int column)
    {
        switch (column) {
        case 0: return row.field;
        case 1: return !row.hasLeft ? QString()
            : row.leftValue.isEmpty() ? executablecomparedialog_detail::text("(空)") : row.leftValue;
        case 2: return !row.hasRight ? QString()
            : row.rightValue.isEmpty() ? executablecomparedialog_detail::text("(空)") : row.rightValue;
        case 3: return row.equal ? executablecomparedialog_detail::text("相同")
                                 : executablecomparedialog_detail::text("不同");
        default: return QVariant();
        }
    }

    bool matchesItem(const executablecomparedialog_detail::RowItem& item) const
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

    void buildBuckets()
    {
        using namespace executablecomparedialog_detail;
        QMap<QString, GroupBucket> map;
        const QList<QPair<QString, QString>> fixedOrder = {
            {QStringLiteral("basic"), text("基本信息与版本资源")},
            {QStringLiteral("pe_header"), text("PE 头与数据目录")},
            {QStringLiteral("sections"), text("节表（按名称对齐）")},
            {QStringLiteral("signature"), text("数字签名")},
            {QStringLiteral("exports_meta"), text("导出表概览")},
            {QStringLiteral("imports_meta"), text("导入表概览")}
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
        for (const QString& f : fields) {
            RowItem item;
            item.field = f;
            item.hasLeft = result_->left.fields.contains(f);
            item.hasRight = result_->right.fields.contains(f);
            item.leftValue = result_->left.fields.value(f);
            item.rightValue = result_->right.fields.value(f);
            item.equal = item.hasLeft && item.hasRight && item.leftValue == item.rightValue;
            if (!matchesItem(item)) continue;
            const QString gKey = classifyFieldGroup(f);
            item.groupKey = gKey;
            GroupBucket& b = map[gKey];
            b.items.append(item);
            if (!item.equal) ++b.diffCount;
        }
        for (const auto& pair : fixedOrder) {
            const GroupBucket& b = map[pair.first];
            if (!b.items.isEmpty()) {
                buckets_.append(b);
            }
        }

        // Export symbols group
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
            expBucket.title = text("导出符号");
            for (const QString& name : sorted) {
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

        // Import functions grouped by DLL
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
            for (const QString& dk : dllKeys) {
                const QString dll = displayDll.value(dk);
                const QSet<QString>& sL = mapL[dk];
                const QSet<QString>& sR = mapR[dk];
                QSet<QString> allFns = sL;
                allFns.unite(sR);
                QStringList fnList = allFns.values();
                fnList.sort(Qt::CaseInsensitive);
                GroupBucket impBucket;
                impBucket.key = QStringLiteral("import_") + dk;
                impBucket.title = text("导入函数 · %1").arg(dll);
                for (const QString& fn : fnList) {
                    RowItem item;
                    item.groupKey = impBucket.key;
                    item.field = QStringLiteral("  ") + fn;
                    item.hasLeft = sL.contains(fn);
                    item.hasRight = sR.contains(fn);
                    item.leftValue = item.hasLeft ? text("已导入") : QString();
                    item.rightValue = item.hasRight ? text("已导入") : QString();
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

    void sortBuckets()
    {
        const int col = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        std::stable_sort(buckets_.begin(), buckets_.end(),
                         [order](const executablecomparedialog_detail::GroupBucket& a,
                                 const executablecomparedialog_detail::GroupBucket& b) {
            const int cmp = QString::localeAwareCompare(a.title, b.title);
            return order == Qt::AscendingOrder ? cmp < 0 : cmp > 0;
        });
        for (auto& bucket : buckets_) {
            std::stable_sort(bucket.items.begin(), bucket.items.end(),
                             [col, order](const executablecomparedialog_detail::RowItem& a,
                                          const executablecomparedialog_detail::RowItem& b) {
                const int cmp = QString::localeAwareCompare(
                    displayValue(a, col).toString(),
                    displayValue(b, col).toString());
                return order == Qt::AscendingOrder ? cmp < 0 : cmp > 0;
            });
        }
    }

    void rebuildVisibleRows()
    {
        using namespace executablecomparedialog_detail;
        rows_.clear();
        for (const GroupBucket& b : buckets_) {
            const bool collapsed = collapsedGroups_.value(b.key, false);
            RowItem header;
            header.isGroupHeader = true;
            header.groupKey = b.key;
            header.field = QStringLiteral("%1 %2（共 %3 项%4）")
                .arg(collapsed ? QString::fromUtf8("▶") : QString::fromUtf8("▼"))
                .arg(b.title)
                .arg(b.items.size())
                .arg(b.diffCount > 0 ? text("，差异 %1 项").arg(b.diffCount) : QString());
            header.equal = (b.diffCount == 0);
            rows_.append(header);
            if (!collapsed) {
                for (const RowItem& item : b.items) {
                    rows_.append(item);
                }
            }
        }
    }

    const executablecompare::ExecutableCompareResult* result_;
    QString lastLeftPath_;
    QString lastRightPath_;
    bool differencesOnly_;
    QString filterText_;
    QVector<executablecomparedialog_detail::GroupBucket> buckets_;
    QVector<executablecomparedialog_detail::RowItem> rows_;
    QMap<QString, bool> collapsedGroups_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_EXECUTABLECOMPAREDIALOG_MODEL_H
