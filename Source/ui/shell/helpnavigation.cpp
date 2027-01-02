#include "helpnavigation.h"

#include "apptheme.h"
#include "workflowux.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>
#include <QFont>
#include <QHelpEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QToolTip>

namespace helpnav {

HelpNavItemDelegate::HelpNavItemDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void HelpNavItemDelegate::paint(QPainter* painter,
                                const QStyleOptionViewItem& option,
                                const QModelIndex& index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const bool selected = (opt.state & QStyle::State_Selected) != 0;
    const bool active = ((opt.state & QStyle::State_Active) != 0)
        && opt.widget && opt.widget->hasFocus();
    const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    if (painter) {
        QColor pillBg;
        if (selected && active) {
            pillBg = tk.accentFill;
        } else if (selected) {
            pillBg = apptheme::blendOver(
                QColor(tk.textPrimary.red(), tk.textPrimary.green(), tk.textPrimary.blue(), dark ? 36 : 26),
                tk.sidebar);
        } else if (hovered) {
            pillBg = tk.hoverSurface;
        }
        if (pillBg.isValid()) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(pillBg);
            painter->drawRoundedRect(QRectF(opt.rect).adjusted(0.0, 1.0, 0.0, -1.0), 7.0, 7.0);
            painter->restore();
        }
    }

    if (selected && active) {
        opt.palette.setColor(QPalette::Text, Qt::white);
        opt.palette.setColor(QPalette::HighlightedText, Qt::white);
        opt.font.setWeight(QFont::DemiBold);
    } else if (selected) {
        opt.palette.setColor(QPalette::Text, tk.textPrimary);
        opt.palette.setColor(QPalette::HighlightedText, tk.textPrimary);
        opt.font.setWeight(QFont::DemiBold);
    } else {
        opt.palette.setColor(QPalette::Text, tk.textPrimary);
    }
    opt.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
    const QStyle* st = opt.widget ? opt.widget->style() : QApplication::style();
    st->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
}

void HelpNavItemDelegate::initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const
{
    QStyledItemDelegate::initStyleOption(option, index);
    if (!option) {
        return;
    }
    const QVariant iconVar = index.data(kIconIdRole);
    if (!iconVar.isValid()) {
        return;
    }
    const auto iconId = static_cast<apptheme::IconId>(iconVar.toInt());
    const bool selected = (option->state & QStyle::State_Selected) != 0;
    const bool active = ((option->state & QStyle::State_Active) != 0)
        && option->widget && option->widget->hasFocus();
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (selected && active) {
        option->icon = apptheme::icon(iconId, Qt::white);
    } else if (selected) {
        option->icon = apptheme::icon(iconId, tk.textPrimary);
    } else {
        option->icon = apptheme::icon(iconId, tk.textMuted);
    }
}

bool HelpNavItemDelegate::helpEvent(QHelpEvent* event,
                                    QAbstractItemView* view,
                                    const QStyleOptionViewItem& option,
                                    const QModelIndex& index)
{
    if (event && event->type() == QEvent::ToolTip && view && index.isValid()) {
        const QString text = index.data(Qt::DisplayRole).toString();
        if (!text.isEmpty()) {
            QStyleOptionViewItem opt = option;
            initStyleOption(&opt, index);
            const QStyle* st = view->style();
            const QRect textRect = st
                ? st->subElementRect(QStyle::SE_ItemViewItemText, &opt, view)
                : opt.rect;
            const int avail = qMax(0, textRect.width() - 4);
            if (opt.fontMetrics.horizontalAdvance(text) > avail) {
                workflowux::showPlainToolTip(event->globalPos(), text, view, opt.rect);
                return true;
            }
        }
        QToolTip::hideText();
        return true;
    }
    return QStyledItemDelegate::helpEvent(event, view, option, index);
}

TopicFilterProxyModel::TopicFilterProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent)
{
    setRecursiveFilteringEnabled(true);
}

void TopicFilterProxyModel::setQuery(const QString& query)
{
    const QString trimmed = query.trimmed();
    if (query_ == trimmed) {
        return;
    }
    query_ = trimmed;
    invalidateFilter();
}

int TopicFilterProxyModel::visibleTopicCount() const
{
    int count = 0;
    const int volRows = rowCount();
    for (int v = 0; v < volRows; ++v) {
        const QModelIndex volIdx = index(v, 0);
        count += rowCount(volIdx);
    }
    return count;
}

QModelIndex TopicFilterProxyModel::findTopicProxyIndex(const QString& topicId) const
{
    const int volRows = rowCount();
    for (int v = 0; v < volRows; ++v) {
        const QModelIndex volIdx = index(v, 0);
        const int topicRows = rowCount(volIdx);
        for (int t = 0; t < topicRows; ++t) {
            const QModelIndex topicIdx = index(t, 0, volIdx);
            if (topicIdx.data(kTopicIdRole).toString() == topicId) {
                return topicIdx;
            }
        }
    }
    return {};
}

QModelIndex TopicFilterProxyModel::firstVisibleTopicIndex() const
{
    const int volRows = rowCount();
    for (int v = 0; v < volRows; ++v) {
        const QModelIndex volIdx = index(v, 0);
        if (rowCount(volIdx) > 0) {
            return index(0, 0, volIdx);
        }
    }
    return {};
}

bool TopicFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    if (query_.isEmpty()) {
        return true;
    }
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    const QString topicId = idx.data(kTopicIdRole).toString();
    if (topicId.isEmpty()) {
        return false;
    }
    const QString corpus = idx.data(kSearchCorpusRole).toString();
    return corpus.contains(query_, Qt::CaseInsensitive);
}

} // namespace helpnav
