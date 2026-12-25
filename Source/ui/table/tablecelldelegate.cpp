#include "tablecelldelegate.h"
#include "tablegridmodel.h"
#include "apptheme.h"

#include <QApplication>
#include <QPainter>
#include <QPalette>

TableCellDelegate::TableCellDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void TableCellDelegate::paint(QPainter* painter,
                              const QStyleOptionViewItem& option,
                              const QModelIndex& index) const
{
    QStyleOptionViewItem padded = option;
    padded.rect = option.rect.adjusted(5, 0, -8, 0);
    const bool selected = option.state & QStyle::State_Selected;
    const bool minorDiff = index.data(TableGridModel::MinorDiffRole).toBool();
    const bool dark = apptheme::isAppDarkPalette();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    const auto drawMinorIndicator = [&]() {
        if (!minorDiff) return;
        painter->save();
        painter->fillRect(QRect(option.rect.left(), option.rect.top() + 1, 2,
                                qMax(1, option.rect.height() - 2)),
                          tk.borderStrong);
        painter->restore();
    };

    if (!selected) {
        const QVariant bg = index.data(Qt::BackgroundRole);
        if (bg.canConvert<QBrush>() && bg.value<QBrush>().style() != Qt::NoBrush) {
            painter->fillRect(option.rect, bg.value<QBrush>());
        }
        drawMinorIndicator();
        QStyledItemDelegate::paint(painter, padded, index);
        return;
    }
    QStyleOptionViewItem base = padded;
    base.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
    const QVariant bg = index.data(Qt::BackgroundRole);
    if (bg.canConvert<QBrush>() && bg.value<QBrush>().style() != Qt::NoBrush) {
        painter->fillRect(option.rect, bg.value<QBrush>());
    }
    drawMinorIndicator();
    QStyledItemDelegate::paint(painter, base, index);

    QColor tint = tk.accentSoft;
    tint.setAlpha(dark ? 72 : 52);
    const QColor edge = tk.accent;
    painter->save();
    painter->fillRect(option.rect, tint);
    painter->setPen(QPen(edge, 1));
    painter->drawRect(option.rect.adjusted(0, 0, -1, -1));
    if (option.state & QStyle::State_HasFocus) {
        painter->setPen(QPen(edge, 2));
        painter->drawRect(option.rect.adjusted(1, 1, -2, -2));
    }
    painter->restore();
}
