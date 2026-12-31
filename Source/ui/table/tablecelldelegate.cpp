#include "tablecelldelegate.h"
#include "tablegridmodel.h"
#include "apptheme_tokens.h"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPalette>
#include <QStyle>

TableCellDelegate::TableCellDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void TableCellDelegate::setPendingInitialText(int row, int col, const QString& fullText)
{
    hasPendingText_ = true;
    pendingRow_ = row;
    pendingCol_ = col;
    pendingText_ = fullText;
}

QWidget* TableCellDelegate::createEditor(QWidget* parent,
                                         const QStyleOptionViewItem& option,
                                         const QModelIndex& index) const
{
    Q_UNUSED(index);
    auto* editor = new QLineEdit(parent);
    editor->setObjectName(QStringLiteral("tableInCellEditor"));
    editor->setFont(option.font);
    editor->setFrame(true);
    editor->setContentsMargins(0, 0, 0, 0);
    return editor;
}

void TableCellDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const
{
    auto* lineEdit = qobject_cast<QLineEdit*>(editor);
    if (!lineEdit) {
        QStyledItemDelegate::setEditorData(editor, index);
        return;
    }
    QString text = index.data(Qt::EditRole).toString();
    if (hasPendingText_ && index.row() == pendingRow_ && index.column() == pendingCol_) {
        text = pendingText_;
        hasPendingText_ = false;
        pendingText_.clear();
    }
    lineEdit->setText(text);
    lineEdit->selectAll();
}

void TableCellDelegate::setModelData(QWidget* editor,
                                     QAbstractItemModel* model,
                                     const QModelIndex& index) const
{
    auto* lineEdit = qobject_cast<QLineEdit*>(editor);
    if (!lineEdit || !model) {
        QStyledItemDelegate::setModelData(editor, model, index);
        return;
    }
    model->setData(index, lineEdit->text(), Qt::EditRole);
}

void TableCellDelegate::updateEditorGeometry(QWidget* editor,
                                             const QStyleOptionViewItem& option,
                                             const QModelIndex& index) const
{
    Q_UNUSED(index);
    if (editor) {
        editor->setGeometry(option.rect);
    }
}

bool TableCellDelegate::eventFilter(QObject* object, QEvent* event)
{
    auto* editor = qobject_cast<QWidget*>(object);
    if (editor && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        const int key = ke->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            emit commitData(editor);
            emit closeEditor(editor, QAbstractItemDelegate::SubmitModelCache);
            return true;
        }
        if (key == Qt::Key_Tab) {
            emit commitData(editor);
            emit closeEditor(editor, QAbstractItemDelegate::EditNextItem);
            return true;
        }
        if (key == Qt::Key_Backtab) {
            emit commitData(editor);
            emit closeEditor(editor, QAbstractItemDelegate::EditPreviousItem);
            return true;
        }
        if (key == Qt::Key_Escape) {
            emit closeEditor(editor, QAbstractItemDelegate::RevertModelCache);
            return true;
        }
    }
    return QStyledItemDelegate::eventFilter(object, event);
}

void TableCellDelegate::paint(QPainter* painter,
                              const QStyleOptionViewItem& option,
                              const QModelIndex& index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QBrush bgBrush = opt.backgroundBrush;
    opt.backgroundBrush = Qt::NoBrush;
    opt.rect = option.rect.adjusted(5, 0, -8, 0);

    const bool selected = option.state & QStyle::State_Selected;
    const bool minorDiff = index.data(TableGridModel::MinorDiffRole).toBool();
    const bool dark = apptheme::isAppDarkPalette();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    if (bgBrush.style() != Qt::NoBrush) {
        painter->fillRect(option.rect, bgBrush);
    }
    if (minorDiff) {
        painter->fillRect(QRect(option.rect.left(), option.rect.top() + 1, 2,
                                qMax(1, option.rect.height() - 2)),
                          tk.borderStrong);
    }
    if (selected) {
        opt.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
    }
    const QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    if (!selected) {
        return;
    }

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
