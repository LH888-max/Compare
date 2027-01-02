#include "responsivecommandbar.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QMenu>
#include <QPointer>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSpacerItem>
#include <QToolButton>
#include <QtAlgorithms>

struct ResponsiveCommandBar::Item {
    QAbstractButton* button;
    Priority priority;
    QString fullText;
    QString overflowText;
    QString compactText;
    QAction* overflowAction;
    int requestedMinWidth = 0;
};

struct ResponsiveCommandBar::AuxiliaryItem {
    QWidget* widget = nullptr;
    Priority priority = Secondary;
    QAction* overflowAction = nullptr;
    QList<QPair<QPointer<QAbstractButton>, QAction*>> mirroredButtons;
};

ResponsiveCommandBar::ResponsiveCommandBar(const QString& objectName, QWidget* parent)
    : QWidget(parent),
      layout_(new QHBoxLayout(this)),
      overflowButton_(new QToolButton(this)),
      overflowMenu_(new QMenu(overflowButton_)),
      trailingSpacer_(new QSpacerItem(0, 0, QSizePolicy::Expanding, QSizePolicy::Minimum)),
      hasExplicitStretch_(false)
{
    setObjectName(objectName);
    setProperty("sessionSection", QStringLiteral("commandBar"));
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(3);
    overflowButton_->setObjectName(objectName + QStringLiteral("Overflow"));
    overflowButton_->setText(i18n::tr("更多"));
    overflowButton_->setToolTip(i18n::tr("显示当前宽度下收起的命令"));
    overflowButton_->setAccessibleName(i18n::tr("更多命令"));
    overflowButton_->setPopupMode(QToolButton::InstantPopup);
    overflowButton_->setMenu(overflowMenu_);
    overflowButton_->setFocusPolicy(Qt::StrongFocus);
    overflowButton_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    overflowButton_->hide();
    layout_->addWidget(overflowButton_);
    layout_->addItem(trailingSpacer_);
    connect(overflowMenu_, &QMenu::aboutToShow,
            this, &ResponsiveCommandBar::syncOverflowActions);
}

ResponsiveCommandBar::~ResponsiveCommandBar()
{
    qDeleteAll(items_);
    qDeleteAll(auxiliaryItems_);
}

void ResponsiveCommandBar::addButton(QAbstractButton* button, Priority priority,
                                     const QString& compactText)
{
    Item* item = new Item;
    item->button = button;
    item->priority = priority;
    item->fullText = button->text();
    item->overflowText = !button->text().isEmpty() ? button->text() : button->toolTip();
    item->compactText = compactText;
    item->requestedMinWidth = button->minimumWidth();
    item->overflowAction = new QAction(button->icon(), item->overflowText, overflowMenu_);
    if (!button->toolTip().isEmpty()) {
        item->overflowAction->setToolTip(button->toolTip());
        item->overflowAction->setStatusTip(button->toolTip());
    }
    item->overflowAction->setCheckable(button->isCheckable());
    overflowMenu_->addAction(item->overflowAction);
    connect(item->overflowAction, &QAction::triggered, button, [button]() {
        button->click();
    });
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    items_.append(item);
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertWidget(overflowIndex >= 0 ? overflowIndex : layout_->count(), button);
    modeDirty_ = true;
    if (isVisible()) {
        updateMode();
    }
}

void ResponsiveCommandBar::addSeparator(Priority priority)
{
    auto* sep = new QFrame(this);
    sep->setProperty("commandSeparator", true);
    sep->setFrameShape(QFrame::NoFrame);
    sep->setFixedSize(3, 16);
    addAuxiliaryWidget(sep, priority, 0);
}

void ResponsiveCommandBar::addWidget(QWidget* widget, int stretch)
{
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertWidget(overflowIndex >= 0 ? overflowIndex : layout_->count(), widget, stretch);
    if (widget && stretch == 0) {
        AuxiliaryItem* item = new AuxiliaryItem;
        item->widget = widget;
        item->priority = Essential;
        auxiliaryItems_.append(item);
        modeDirty_ = true;
        if (isVisible()) {
            updateMode();
        }
    }
}

void ResponsiveCommandBar::addAuxiliaryWidget(QWidget* widget, Priority priority,
                                              int stretch, QAction* overflowAction)
{
    AuxiliaryItem* item = new AuxiliaryItem;
    item->widget = widget;
    item->priority = priority;
    item->overflowAction = overflowAction;
    if (overflowAction) {
        if (!overflowMenu_->actions().contains(overflowAction)) {
            overflowMenu_->addAction(overflowAction);
        }
    } else if (widget && !widget->property("commandSeparator").toBool()) {
        // Automatically mirror child buttons (e.g., SegmentedGroup) into overflow menu
        // so folded interactive auxiliary widgets never silently vanish on narrow/split views.
        const QList<QAbstractButton*> childBtns = widget->findChildren<QAbstractButton*>();
        for (QAbstractButton* btn : childBtns) {
            if (!btn) continue;
            const QString label = !btn->text().isEmpty() ? btn->text() : btn->toolTip();
            if (label.isEmpty()) continue;
            auto* act = new QAction(btn->icon(), label, overflowMenu_);
            act->setCheckable(btn->isCheckable());
            if (!btn->toolTip().isEmpty()) {
                act->setToolTip(btn->toolTip());
                act->setStatusTip(btn->toolTip());
            }
            connect(act, &QAction::triggered, btn, [btn]() {
                if (btn->isEnabled()) btn->click();
            });
            overflowMenu_->addAction(act);
            item->mirroredButtons.append(qMakePair(QPointer<QAbstractButton>(btn), act));
        }
    }
    auxiliaryItems_.append(item);
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertWidget(overflowIndex >= 0 ? overflowIndex : layout_->count(), widget, stretch);
    modeDirty_ = true;
    if (isVisible()) {
        updateMode();
    }
}

void ResponsiveCommandBar::addStretch(int stretch)
{
    hasExplicitStretch_ = true;
    trailingSpacer_->changeSize(0, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertStretch(overflowIndex >= 0 ? overflowIndex : layout_->count(), stretch);
}

void ResponsiveCommandBar::refreshLayout()
{
    modeDirty_ = true;
    updateMode();
}

int ResponsiveCommandBar::stableHeight() const
{
    int height = overflowButton_->sizeHint().height();
    for (const Item* item : items_) {
        height = qMax(height, item->button->sizeHint().height());
    }
    for (const AuxiliaryItem* item : auxiliaryItems_) {
        height = qMax(height, item->widget->sizeHint().height());
    }
    const QMargins margins = layout_->contentsMargins();
    return height + margins.top() + margins.bottom();
}

QSize ResponsiveCommandBar::sizeHint() const
{
    QSize hint = QWidget::sizeHint();
    hint.setHeight(qMax(hint.height(), stableHeight()));
    return hint;
}

QSize ResponsiveCommandBar::minimumSizeHint() const
{
    QSize hint = QWidget::minimumSizeHint();
    hint.setHeight(qMax(hint.height(), stableHeight()));
    return hint;
}

void ResponsiveCommandBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateMode();
}

void ResponsiveCommandBar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    updateMode();
}

void ResponsiveCommandBar::syncOverflowActions()
{
    for (Item* item : items_) {
        const bool extHidden = item->button && item->button->property("bfcCommandHidden").toBool();
        item->overflowAction->setEnabled(!extHidden && item->button->isEnabled());
        item->overflowAction->setVisible(!extHidden && item->button->isHidden());
        if (item->button->isCheckable()) {
            item->overflowAction->setChecked(item->button->isChecked());
        }
    }
    for (AuxiliaryItem* item : auxiliaryItems_) {
        const bool extHidden = item->widget && item->widget->property("bfcCommandHidden").toBool();
        const bool folded = !extHidden && item->widget && item->widget->isHidden();
        if (item->overflowAction) {
            item->overflowAction->setVisible(folded);
        }
        for (const auto& pair : std::as_const(item->mirroredButtons)) {
            QAbstractButton* btn = pair.first.data();
            QAction* act = pair.second;
            if (!act) continue;
            const bool showAct = folded && btn != nullptr;
            act->setVisible(showAct);
            if (showAct) {
                act->setEnabled(btn->isEnabled());
                if (btn->isCheckable()) {
                    act->setChecked(btn->isChecked());
                }
            }
        }
    }
}

void ResponsiveCommandBar::updateMode()
{
    const int winW = window() ? window()->width() : 0;
    const int selfW = width();
    // Respect narrow containers (such as split-view panes) rather than only the full window width.
    const int logicalWidth = (selfW > 120 && (winW <= 0 || selfW < winW - 80))
        ? selfW
        : (winW > 0 ? winW : selfW);
    const int availWidth = width();
    const int totalCount = items_.size() + auxiliaryItems_.size();
    if (!modeDirty_
        && logicalWidth == lastLogicalWidth_
        && availWidth == lastAvailWidth_
        && totalCount == lastItemCount_) {
        return;
    }
    modeDirty_ = false;
    lastLogicalWidth_ = logicalWidth;
    lastAvailWidth_ = availWidth;
    lastItemCount_ = totalCount;

    const int configuredWideWidth = property("responsiveWideWidth").toInt();
    const int configuredCompactWidth = property("responsiveCompactWidth").toInt();
    const int wideWidth = configuredWideWidth > 0 ? configuredWideWidth : 1200;
    const int compactWidth = configuredCompactWidth > 0 ? configuredCompactWidth : 960;
    const QString mode = logicalWidth >= wideWidth
        ? QStringLiteral("wide")
        : logicalWidth >= compactWidth
            ? QStringLiteral("compact")
            : QStringLiteral("overflow");
    currentMode_ = mode;
    setProperty("responsiveMode", mode);

    bool hasOverflow = false;
    for (Item* item : items_) {
        if (item->button && item->button->property("bfcCommandHidden").toBool()) {
            item->button->setVisible(false);
            continue;
        }
        const bool visible = item->priority != OverflowOnly
            && (item->priority == Essential
                || (item->priority == Secondary && mode != QStringLiteral("overflow"))
                || (item->priority == WideOnly && mode == QStringLiteral("wide")));
        item->button->setVisible(visible);
        const QString workflowText =
            item->button->property("workflowCommandText").toString();
        const QString fullText = workflowText.isEmpty() ? item->fullText : workflowText;
        item->button->setText(!workflowText.isEmpty()
                                  || mode == QStringLiteral("wide")
                                  || item->compactText.isEmpty()
                                  ? fullText
                                  : item->compactText);
        if (!workflowText.isEmpty()) {
            item->overflowAction->setText(fullText);
        }
        hasOverflow = hasOverflow || !visible;
    }
    const auto auxHasOverflowEntry = [](const AuxiliaryItem* item) {
        return item && (item->overflowAction != nullptr || !item->mirroredButtons.isEmpty());
    };
    for (AuxiliaryItem* item : auxiliaryItems_) {
        if (item->widget && item->widget->property("bfcCommandHidden").toBool()) {
            item->widget->setVisible(false);
            continue;
        }
        const bool visible = item->priority != OverflowOnly
            && (item->priority == Essential
                || (item->priority == Secondary && mode != QStringLiteral("overflow"))
                || (item->priority == WideOnly && mode == QStringLiteral("wide")));
        item->widget->setVisible(visible);
        if (!visible && auxHasOverflowEntry(item)) {
            hasOverflow = true;
        }
    }

    // Dynamic sizeHint()-aware overflow fallback when real child widths exceed the bar.
    if (availWidth > 0) {
        const auto effectiveWidth = [](QWidget* w, int requestedMinW, bool preferHint) {
            if (!w) return 0;
            const auto policy = w->sizePolicy().horizontalPolicy();
            const int hint = (policy == QSizePolicy::Fixed || policy == QSizePolicy::Maximum)
                ? w->sizeHint().width()
                : w->minimumSizeHint().width();
            if (preferHint) {
                return qMax(requestedMinW, hint);
            }
            if (requestedMinW > 0) {
                return requestedMinW;
            }
            return hint;
        };
        const auto computeNeeded = [this, &effectiveWidth](bool includeOverflowBtn, bool preferHint) {
            const QMargins m = layout_->contentsMargins();
            const int spacing = qMax(0, layout_->spacing());
            int total = m.left() + m.right();
            int count = 0;
            for (const Item* item : items_) {
                if (item->button && !item->button->isHidden()) {
                    total += effectiveWidth(item->button, item->requestedMinWidth, preferHint);
                    ++count;
                }
            }
            for (const AuxiliaryItem* item : auxiliaryItems_) {
                if (item->widget && !item->widget->isHidden()) {
                    total += effectiveWidth(item->widget, 0, preferHint);
                    ++count;
                }
            }
            if (includeOverflowBtn && overflowButton_) {
                total += effectiveWidth(overflowButton_, 0, preferHint);
                ++count;
            }
            if (count > 1) {
                total += spacing * (count - 1);
            }
            return total;
        };
        const auto foldTier = [&](Priority tier, bool preferHint) {
            for (auto it = items_.crbegin(); it != items_.crend(); ++it) {
                if (computeNeeded(hasOverflow, preferHint) <= availWidth) break;
                Item* item = *it;
                if (item->priority == tier && !item->button->isHidden()) {
                    item->button->setVisible(false);
                    hasOverflow = true;
                }
            }
            for (auto it = auxiliaryItems_.crbegin(); it != auxiliaryItems_.crend(); ++it) {
                if (computeNeeded(hasOverflow, preferHint) <= availWidth) break;
                AuxiliaryItem* item = *it;
                if (item->priority == tier && !item->widget->isHidden()) {
                    item->widget->setVisible(false);
                    if (auxHasOverflowEntry(item)) {
                        hasOverflow = true;
                    }
                }
            }
        };
        if (computeNeeded(hasOverflow, true) > availWidth) {
            // Fold optional WideOnly items using true sizeHint() so buttons never clip.
            foldTier(WideOnly, true);
        }
        if (computeNeeded(hasOverflow, false) > availWidth) {
            // Drop purely decorative separators before folding real action buttons
            for (auto it = auxiliaryItems_.crbegin(); it != auxiliaryItems_.crend(); ++it) {
                if (computeNeeded(hasOverflow, false) <= availWidth) break;
                AuxiliaryItem* item = *it;
                if (item->widget && !item->widget->isHidden()
                    && item->widget->property("commandSeparator").toBool()) {
                    item->widget->setVisible(false);
                }
            }
        }
        if (computeNeeded(hasOverflow, false) > availWidth) {
            foldTier(Secondary, false);
        }
    }

    overflowButton_->setVisible(hasOverflow);
    syncOverflowActions();
}
