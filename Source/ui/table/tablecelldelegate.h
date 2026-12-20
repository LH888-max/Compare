#ifndef TABLECELLDELEGATE_H
#define TABLECELLDELEGATE_H

#include <QStyledItemDelegate>

class TableCellDelegate : public QStyledItemDelegate {
public:
    explicit TableCellDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

#endif // TABLECELLDELEGATE_H
