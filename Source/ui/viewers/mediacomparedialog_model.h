#ifndef BFC_MEDIACOMPAREDIALOG_MODEL_H
#define BFC_MEDIACOMPAREDIALOG_MODEL_H

#include "apptheme.h"
#include "mediacomparer.h"
#include "pairedresultview.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QPalette>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace mediacomparedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace mediacomparedialog_detail

class MediaResultModel : public QAbstractTableModel {
public:
    explicit MediaResultModel(QObject* parent)
        : QAbstractTableModel(parent), result_(0), sortColumn_(0),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : fields_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 4;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!result_ || !index.isValid() || index.row() < 0
            || index.row() >= fields_.size() || index.column() < 0
            || index.column() >= 4) {
            return QVariant();
        }
        const QString& field = fields_.at(index.row());
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        const QString leftValue = result_->left.fields.value(field);
        const QString rightValue = result_->right.fields.value(field);
        const bool equal = hasLeft && hasRight && leftValue == rightValue;
        if (role == PairedResultView::OverviewColorRole) {
            if (equal) return QVariant();
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if (hasLeft && !hasRight) return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark).darker(dark ? 65 : 135);
            if (!hasLeft && hasRight) return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark).darker(dark ? 65 : 135);
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark).darker(dark ? 65 : 135);
        }
        if (role == Qt::BackgroundRole) {
            if (equal) return QVariant();
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if ((index.column() == 1 && !hasLeft) || (index.column() == 2 && !hasRight)) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (hasLeft && !hasRight) {
                return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
            }
            if (!hasLeft && hasRight) {
                return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
            }
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        if (role == Qt::UserRole + 1) {
            return !equal;
        }
        if (role == Qt::ToolTipRole && index.column() <= 2) {
            return displayValue(field, index.column());
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        return displayValue(field, index.column());
    }

    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {"标签", "值", "值", "状态"};
        return section >= 0 && section < 4 ? mediacomparedialog_detail::text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 4) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortFields();
        endResetModel();
    }

    void refresh(const mediacompare::MediaCompareResult* result,
                 bool differencesOnly,
                 const QString& filterText = QString())
    {
        beginResetModel();
        result_ = result && result->ok ? result : 0;
        fields_.clear();
        if (result_) {
            QSet<QString> fieldSet;
            for (auto it = result_->left.fields.constBegin();
                 it != result_->left.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            for (auto it = result_->right.fields.constBegin();
                 it != result_->right.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            fields_ = fieldSet.values();
            fields_.sort(Qt::CaseInsensitive);
            if (differencesOnly) {
                for (int i = fields_.size() - 1; i >= 0; --i) {
                    const QString& field = fields_.at(i);
                    const bool hasLeft = result_->left.fields.contains(field);
                    const bool hasRight = result_->right.fields.contains(field);
                    if (hasLeft == hasRight
                        && (!hasLeft || result_->left.fields.value(field)
                                           == result_->right.fields.value(field))) {
                        fields_.removeAt(i);
                    }
                }
            }
            const QString needle = filterText.trimmed();
            if (!needle.isEmpty()) {
                for (int i = fields_.size() - 1; i >= 0; --i) {
                    const QString& field = fields_.at(i);
                    const QString lv = result_->left.fields.value(field);
                    const QString rv = result_->right.fields.value(field);
                    if (!field.contains(needle, Qt::CaseInsensitive)
                        && !lv.contains(needle, Qt::CaseInsensitive)
                        && !rv.contains(needle, Qt::CaseInsensitive)) {
                        fields_.removeAt(i);
                    }
                }
            }
            sortFields();
        }
        endResetModel();
    }

private:
    QVariant displayValue(const QString& field, int column) const
    {
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        const QString leftValue = result_->left.fields.value(field);
        const QString rightValue = result_->right.fields.value(field);
        const bool equal = hasLeft && hasRight && leftValue == rightValue;
        switch (column) {
        case 0: return field;
        case 1: return !hasLeft ? QString() : leftValue.isEmpty() ? mediacomparedialog_detail::text("(空)") : leftValue;
        case 2: return !hasRight ? QString() : rightValue.isEmpty() ? mediacomparedialog_detail::text("(空)") : rightValue;
        case 3: return equal ? mediacomparedialog_detail::text("相同") : mediacomparedialog_detail::text("不同");
        default: return QVariant();
        }
    }

    void sortFields()
    {
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        std::stable_sort(fields_.begin(), fields_.end(),
                         [this, column, order](const QString& left,
                                               const QString& right) {
            const int comparison = QString::localeAwareCompare(
                displayValue(left, column).toString(),
                displayValue(right, column).toString());
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    const mediacompare::MediaCompareResult* result_;
    QStringList fields_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_MEDIACOMPAREDIALOG_MODEL_H
