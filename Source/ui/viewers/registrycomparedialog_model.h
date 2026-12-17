#ifndef BFC_REGISTRYCOMPAREDIALOG_MODEL_H
#define BFC_REGISTRYCOMPAREDIALOG_MODEL_H

#include "apptheme.h"
#include "pairedresultview.h"
#include "registrycomparer.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QVector>

#include <algorithm>

namespace registrycomparedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline QString registryFieldStatus(const registrycompare::RegistryDifference& difference)
{
    if (difference.kind != registrycompare::Modified) {
        return registrycompare::differenceKindName(difference.kind);
    }
    const bool typeChanged = difference.typeA != difference.typeB;
    const bool valueChanged = difference.valueA != difference.valueB;
    if (typeChanged && valueChanged) {
        return text("类型和数据已修改");
    }
    if (typeChanged) {
        return text("类型已修改");
    }
    if (valueChanged) {
        return text("数据已修改");
    }
    return registrycompare::differenceKindName(difference.kind);
}

inline QString displayKeyAndValue(const registrycompare::RegistryDifference& difference)
{
    if (difference.identity.startsWith(QStringLiteral("K:"))) {
        return !difference.keyPath.isEmpty() ? difference.keyPath : difference.identity.mid(2);
    }
    if (difference.identity.startsWith(QStringLiteral("D:"))) {
        const QString base = !difference.keyPath.isEmpty() ? difference.keyPath : difference.identity.mid(2);
        return base + text("\\（默认值）");
    }
    if (!difference.keyPath.isEmpty() && !difference.valueName.isEmpty()) {
        return difference.keyPath + QLatin1Char('\\') + difference.valueName;
    }
    return difference.identity.size() > 2 ? difference.identity.mid(2) : difference.identity;
}

inline QString displayValueData(const QString& type, const QString& rawData)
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

} // namespace registrycomparedialog_detail

class RegistryResultModel : public QAbstractTableModel {
public:
    explicit RegistryResultModel(QObject* parent)
        : QAbstractTableModel(parent), sortColumn_(1),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 7;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0
            || index.row() >= rows_.size() || index.column() < 0
            || index.column() >= 7) {
            return QVariant();
        }
        const registrycompare::RegistryDifference& difference =
            entries_.at(rows_.at(index.row()));
        if (role == PairedResultView::OverviewColorRole) {
            if (difference.kind == registrycompare::Equal) return QVariant();
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if (difference.kind == registrycompare::LeftOnly) {
                return dark ? QColor(245, 158, 11) : QColor(217, 119, 6);
            }
            if (difference.kind == registrycompare::RightOnly) {
                return dark ? QColor(96, 165, 250) : QColor(37, 99, 235);
            }
            return dark ? QColor(248, 113, 113) : QColor(239, 68, 68);
        }
        if (role == Qt::BackgroundRole) {
            if (difference.kind == registrycompare::Equal) {
                return QVariant();
            }
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            const bool missingLeft = difference.kind == registrycompare::RightOnly
                && (index.column() == 2 || index.column() == 3);
            const bool missingRight = difference.kind == registrycompare::LeftOnly
                && (index.column() == 4 || index.column() == 5);
            if (missingLeft || missingRight) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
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
            const QColor changedRed = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
            const QColor changedGreen = apptheme::diffColor(apptheme::DiffColorRole::Equal, dark);
            if (typeChanged && index.column() == 2) return changedRed;
            if (typeChanged && index.column() == 4) return changedGreen;
            if (valueChanged && index.column() == 3) return changedRed;
            if (valueChanged && index.column() == 5) return changedGreen;
            return changedRed;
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

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {
            "条目", "键路径 / 值名", "类型", "数据", "类型", "数据", "状态"
        };
        return section >= 0 && section < 7 ? registrycomparedialog_detail::text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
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

    void refresh(const registrycompare::RegistryCompareResult* result,
                 int filterMode,
                 const QString& searchText = QString())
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

private:
    QVariant value(const registrycompare::RegistryDifference& difference,
                   int column) const
    {
        switch (column) {
        case 0: return difference.identity.startsWith(QStringLiteral("K:"))
            ? registrycomparedialog_detail::text("键")
            : registrycomparedialog_detail::text("值");
        case 1: return registrycomparedialog_detail::displayKeyAndValue(difference);
        case 2: return difference.typeA;
        case 3: return registrycomparedialog_detail::displayValueData(difference.typeA, difference.valueA);
        case 4: return difference.typeB;
        case 5: return registrycomparedialog_detail::displayValueData(difference.typeB, difference.valueB);
        case 6: return registrycomparedialog_detail::registryFieldStatus(difference);
        default: return QVariant();
        }
    }

    void sortRows()
    {
        if (entries_.isEmpty()) {
            return;
        }
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this, column, order](int left, int right) {
            const int comparison = QString::localeAwareCompare(
                value(entries_.at(left), column).toString(),
                value(entries_.at(right), column).toString());
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    QVector<registrycompare::RegistryDifference> entries_;
    QVector<int> rows_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_REGISTRYCOMPAREDIALOG_MODEL_H
