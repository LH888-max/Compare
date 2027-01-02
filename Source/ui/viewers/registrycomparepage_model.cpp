#include "registrycomparepage_model.h"

#include "apptheme_tokens.h"
#include "pairedresultview.h"
#include "i18n.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>

#include <algorithm>

namespace registrycomparepage_detail {


QString registryFieldStatus(const registrycompare::RegistryDifference& difference)
{
    if (difference.kind != registrycompare::Modified) {
        return registrycompare::differenceKindName(difference.kind);
    }
    const bool typeChanged = difference.typeA != difference.typeB;
    const bool valueChanged = difference.valueA != difference.valueB;
    if (typeChanged && valueChanged) {
        return i18n::tr("类型和数据已修改");
    }
    if (typeChanged) {
        return i18n::tr("类型已修改");
    }
    if (valueChanged) {
        return i18n::tr("数据已修改");
    }
    return registrycompare::differenceKindName(difference.kind);
}

QString displayKeyAndValue(const registrycompare::RegistryDifference& difference)
{
    if (difference.identity.startsWith(QStringLiteral("K:"))) {
        return !difference.keyPath.isEmpty() ? difference.keyPath : difference.identity.mid(2);
    }
    if (difference.identity.startsWith(QStringLiteral("D:"))) {
        const QString base = !difference.keyPath.isEmpty() ? difference.keyPath : difference.identity.mid(2);
        return base + i18n::tr("\\（默认值）");
    }
    if (!difference.keyPath.isEmpty() && !difference.valueName.isEmpty()) {
        return difference.keyPath + QLatin1Char('\\') + difference.valueName;
    }
    return difference.identity.size() > 2 ? difference.identity.mid(2) : difference.identity;
}

QString displayValueData(const QString& type, const QString& rawData)
{
    if (type == QStringLiteral("REG_DWORD") && !rawData.isEmpty()) {
        bool ok = false;
        const quint32 v = rawData.toUInt(&ok, 16);
        if (ok) {
            return QStringLiteral("0x%1 (%2)").arg(v, 8, 16, QLatin1Char('0')).arg(v);
        }
    }
    return rawData;
}

} // namespace registrycomparepage_detail

RegistryResultModel::RegistryResultModel(QObject* parent)
    : QAbstractTableModel(parent),
      sortColumn_(1),
      sortOrder_(Qt::AscendingOrder)
{
}

int RegistryResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

int RegistryResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 7;
}

QVariant RegistryResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0
        || index.row() >= rows_.size() || index.column() < 0
        || index.column() >= 7) {
        return QVariant();
    }
    const registrycompare::RegistryDifference& difference =
        entries_.at(rows_.at(index.row()));
    if (role == Qt::UserRole) {
        return difference.identity;
    }
    if (role == PairedResultView::OverviewColorRole) {
        if (difference.kind == registrycompare::Equal) return QVariant();
        const bool dark = apptheme::isAppDarkPalette();
        if (difference.kind == registrycompare::LeftOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark).darker(dark ? 65 : 135);
        }
        if (difference.kind == registrycompare::RightOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark).darker(dark ? 65 : 135);
        }
        return apptheme::diffColor(apptheme::DiffColorRole::Different, dark).darker(dark ? 65 : 135);
    }
    if (role == Qt::BackgroundRole) {
        if (difference.kind == registrycompare::Equal) {
            return QVariant();
        }
        const bool dark = apptheme::isAppDarkPalette();
        const bool missingLeft = difference.kind == registrycompare::RightOnly
            && (index.column() == 2 || index.column() == 3);
        const bool missingRight = difference.kind == registrycompare::LeftOnly
            && (index.column() == 4 || index.column() == 5);
        if (missingLeft || missingRight) {
            return apptheme::missingHatchBrush(dark);
        }
        const bool typeChanged = difference.kind == registrycompare::Modified
            && difference.typeA != difference.typeB;
        const bool valueChanged = difference.kind == registrycompare::Modified
            && difference.valueA != difference.valueB;
        if (difference.kind == registrycompare::LeftOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
        }
        if (difference.kind == registrycompare::RightOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
        }
        const QColor changedBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        if (typeChanged && (index.column() == 2 || index.column() == 4)) return changedBg;
        if (valueChanged && (index.column() == 3 || index.column() == 5)) return changedBg;
        return changedBg;
    }
    if (role == Qt::UserRole + 1) {
        return difference.kind != registrycompare::Equal;
    }
    if (role == Qt::FontRole && difference.kind == registrycompare::Modified) {
        const bool changedType = difference.typeA != difference.typeB
            && (index.column() == 2 || index.column() == 4);
        const bool changedValue = difference.valueA != difference.valueB
            && (index.column() == 3 || index.column() == 5);
        if (changedType || changedValue) {
            QFont font;
            font.setBold(true);
            return font;
        }
    }
    if (role == Qt::ToolTipRole && index.column() >= 1 && index.column() <= 5) {
        return value(difference, index.column());
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    return value(difference, index.column());
}

QVariant RegistryResultModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {
        i18n::trNoop("条目"), i18n::trNoop("键路径 / 值名"), i18n::trNoop("类型"), i18n::trNoop("数据"), i18n::trNoop("类型"), i18n::trNoop("数据"), i18n::trNoop("状态")
    };
    return section >= 0 && section < 7 ? i18n::tr(headers[section]) : QVariant();
}

void RegistryResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= 7) {
        return;
    }
    beginResetModel();
    sortColumn_ = column;
    sortOrder_ = order;
    sortRows();
    endResetModel();
}

void RegistryResultModel::refresh(const registrycompare::RegistryCompareResult* result,
                                  int filterMode,
                                  const QString& searchText)
{
    beginResetModel();
    entries_.clear();
    rows_.clear();
    const QString needle = searchText.trimmed();
    auto matches = [&needle](const registrycompare::RegistryDifference& d) {
        if (needle.isEmpty()) return true;
        return d.identity.contains(needle, Qt::CaseInsensitive)
            || d.keyPath.contains(needle, Qt::CaseInsensitive)
            || d.valueName.contains(needle, Qt::CaseInsensitive)
            || d.valueA.contains(needle, Qt::CaseInsensitive)
            || d.valueB.contains(needle, Qt::CaseInsensitive);
    };
    if (result && result->ok) {
        if (filterMode == 0 || filterMode == 1) {
            for (const auto& d : result->differences) {
                if (matches(d)) entries_.append(d);
            }
        }
        if (filterMode == 0 || filterMode == 2) {
            for (const auto& e : result->equalEntries) {
                if (matches(e)) entries_.append(e);
            }
        }
        rows_.reserve(entries_.size());
        for (int i = 0; i < entries_.size(); ++i) {
            rows_.append(i);
        }
        sortRows();
    }
    endResetModel();
}

QVariant RegistryResultModel::value(const registrycompare::RegistryDifference& difference,
                                    int column) const
{
    switch (column) {
    case 0: return difference.identity.startsWith(QStringLiteral("K:"))
        ? i18n::tr("键")
        : i18n::tr("值");
    case 1: return registrycomparepage_detail::displayKeyAndValue(difference);
    case 2: return difference.typeA;
    case 3: return registrycomparepage_detail::displayValueData(difference.typeA, difference.valueA);
    case 4: return difference.typeB;
    case 5: return registrycomparepage_detail::displayValueData(difference.typeB, difference.valueB);
    case 6: return registrycomparepage_detail::registryFieldStatus(difference);
    default: return QVariant();
    }
}

void RegistryResultModel::sortRows()
{
    if (entries_.isEmpty() || rows_.size() <= 1) {
        return;
    }
    const int column = sortColumn_;
    const Qt::SortOrder order = sortOrder_;
    struct KeyedRow { int entryIdx; QString key; };
    QVector<KeyedRow> keyed;
    keyed.reserve(rows_.size());
    for (int idx : std::as_const(rows_)) {
        keyed.push_back(KeyedRow{idx, value(entries_.at(idx), column).toString()});
    }
    std::stable_sort(keyed.begin(), keyed.end(), [order](const KeyedRow& a, const KeyedRow& b) {
        const int cmp = QString::localeAwareCompare(a.key, b.key);
        return order == Qt::AscendingOrder ? (cmp < 0) : (cmp > 0);
    });
    for (int i = 0; i < keyed.size(); ++i) rows_[i] = keyed.at(i).entryIdx;
}
