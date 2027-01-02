#ifndef TABLECELLDELEGATE_H
#define TABLECELLDELEGATE_H

#include <QStyledItemDelegate>
#include <QString>

class TableCellDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit TableCellDelegate(QObject* parent = nullptr);

    void setPendingInitialText(int row, int col, const QString& fullText);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    QWidget* createEditor(QWidget* parent,
                          const QStyleOptionViewItem& option,
                          const QModelIndex& index) const override;
    void setEditorData(QWidget* editor, const QModelIndex& index) const override;
    void setModelData(QWidget* editor,
                      QAbstractItemModel* model,
                      const QModelIndex& index) const override;
    void updateEditorGeometry(QWidget* editor,
                              const QStyleOptionViewItem& option,
                              const QModelIndex& index) const override;

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    mutable bool hasPendingText_ = false;
    mutable int pendingRow_ = -1;
    mutable int pendingCol_ = -1;
    mutable QString pendingText_;
};

// Shared inline character-level diff delegate for the bottom cell detail tree.
class TableDetailInlineDelegate final : public QStyledItemDelegate {
    Q_OBJECT

public:
    static constexpr int CounterpartRole = Qt::UserRole + 10;
    static constexpr int IsRightRole = Qt::UserRole + 11;
    static constexpr int MinorRole = Qt::UserRole + 12;

    explicit TableDetailInlineDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

#endif // TABLECELLDELEGATE_H
