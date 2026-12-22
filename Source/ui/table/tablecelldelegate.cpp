#include "tablecelldelegate.h"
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
    const bool selected = option.state & QStyle::State_Selected;
    if (!selected) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    QStyleOptionViewItem base = option;
    base.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
    QStyledItemDelegate::paint(painter, base, index);

    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const apptheme::Tokens tk = apptheme::tokens(dark);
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
