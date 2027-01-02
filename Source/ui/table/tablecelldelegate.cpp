#include "tablecelldelegate.h"
#include "tablegridmodel.h"
#include "apptheme_tokens.h"
#include "textcomparer.h"

#include <QApplication>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPalette>
#include <QStyle>

namespace {

constexpr int kMaxInlineDiffChars = 512;

void paintInlineHighlightedText(QPainter* painter,
                                const QRect& textRect,
                                const QFont& font,
                                const QColor& textColor,
                                Qt::Alignment alignment,
                                const QString& text,
                                const QString& counterpart,
                                bool isRightSide,
                                bool minorDiff,
                                bool dark)
{
    if (!painter || textRect.width() <= 2 || text.isEmpty()) {
        return;
    }
    const QFontMetrics fm(font);
    const QString singleLine = text.contains(QLatin1Char('\n'))
        ? text.left(text.indexOf(QLatin1Char('\n')))
        : text;
    const QString counterpartLine = counterpart.contains(QLatin1Char('\n'))
        ? counterpart.left(counterpart.indexOf(QLatin1Char('\n')))
        : counterpart;
    const QString drawn = fm.elidedText(singleLine, Qt::ElideRight, textRect.width());

    const int drawnWidth = fm.horizontalAdvance(drawn);
    int x0 = textRect.left();
    if (alignment & Qt::AlignRight) {
        x0 = qMax(textRect.left(), textRect.right() - drawnWidth);
    } else if (alignment & Qt::AlignHCenter) {
        x0 = qMax(textRect.left(), textRect.left() + (textRect.width() - drawnWidth) / 2);
    }
    const int baselineY = textRect.top() + (textRect.height() + fm.ascent() - fm.descent()) / 2;

    if (singleLine.size() <= kMaxInlineDiffChars && counterpartLine.size() <= kMaxInlineDiffChars
        && singleLine != counterpartLine) {
        textcompare::TextCompareOptions inlineOpts;
        const textcompare::InlineDifference inlineDiff = isRightSide
            ? textcompare::compareInlineText(counterpartLine, singleLine, inlineOpts)
            : textcompare::compareInlineText(singleLine, counterpartLine, inlineOpts);
        const QVector<textcompare::InlineDifferenceRange>& ranges = isRightSide
            ? inlineDiff.rangesB
            : inlineDiff.rangesA;
        if (!ranges.isEmpty()) {
            const apptheme::Tokens tk = apptheme::tokens(dark);
            QColor highlight = minorDiff
                ? apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark)
                : (isRightSide ? tk.accent : tk.danger);
            highlight.setAlpha(dark ? 96 : 64);

            const int visibleLen = drawn.endsWith(QChar(0x2026)) && drawn.size() < singleLine.size()
                ? qMax(0, drawn.size() - 1)
                : drawn.size();
            const int hlTop = textRect.top() + qMax(2, (textRect.height() - fm.height()) / 2);
            const int hlHeight = qMin(textRect.height() - 4, fm.height());

            painter->save();
            painter->setClipRect(textRect);
            painter->setPen(Qt::NoPen);
            painter->setBrush(highlight);
            for (const auto& r : ranges) {
                if (r.start >= visibleLen || r.length <= 0) continue;
                const int end = qMin(visibleLen, r.start + r.length);
                const int segX = x0 + fm.horizontalAdvance(drawn.left(r.start));
                const int segW = qMax(3, fm.horizontalAdvance(drawn.mid(r.start, end - r.start)));
                painter->drawRoundedRect(QRect(segX, hlTop, segW, qMax(1, hlHeight)), 2, 2);
            }
            painter->restore();
        }
    }

    painter->save();
    painter->setClipRect(textRect);
    painter->setFont(font);
    painter->setPen(textColor);
    painter->drawText(x0, baselineY, drawn);
    painter->restore();
}

} // namespace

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
    const bool isDirty = index.data(TableGridModel::DirtyCellRole).toBool();
    const bool isDiffCell = index.data(TableGridModel::IsDiffCellRole).toBool();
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

    if (isDiffCell && !opt.text.isEmpty()) {
        const QString counterpart = index.data(TableGridModel::CounterpartTextRole).toString();
        const bool isRight = index.data(TableGridModel::IsRightSideRole).toBool();
        const QColor fg = opt.palette.color(QPalette::Text);
        paintInlineHighlightedText(
            painter, opt.rect, opt.font, fg, opt.displayAlignment,
            opt.text, counterpart, isRight, minorDiff, dark);
    } else {
        const QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
    }

    if (isDirty) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(tk.accent);
        const QRect dot(option.rect.right() - 7, option.rect.top() + 3, 5, 5);
        painter->drawEllipse(dot);
        painter->restore();
    }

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

TableDetailInlineDelegate::TableDetailInlineDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void TableDetailInlineDelegate::paint(QPainter* painter,
                                      const QStyleOptionViewItem& option,
                                      const QModelIndex& index) const
{
    if (index.column() != 1 && index.column() != 2) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    const QVariant cpVar = index.data(CounterpartRole);
    if (!cpVar.isValid()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QBrush bgBrush = opt.backgroundBrush;
    opt.backgroundBrush = Qt::NoBrush;
    const bool dark = apptheme::isAppDarkPalette();
    if (bgBrush.style() != Qt::NoBrush) {
        painter->fillRect(option.rect, bgBrush);
    }
    const QRect textRect = option.rect.adjusted(6, 0, -6, 0);
    const QColor fg = (option.state & QStyle::State_Selected)
        ? opt.palette.color(QPalette::HighlightedText)
        : opt.palette.color(QPalette::Text);
    if (option.state & QStyle::State_Selected) {
        painter->fillRect(option.rect, opt.palette.highlight());
    }
    paintInlineHighlightedText(
        painter, textRect, opt.font, fg, Qt::AlignLeft | Qt::AlignVCenter,
        opt.text, cpVar.toString(),
        index.data(IsRightRole).toBool(),
        index.data(MinorRole).toBool(),
        dark);
}
