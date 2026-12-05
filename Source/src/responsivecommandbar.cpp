#include "responsivecommandbar.h"

#include <QAbstractButton>
#include <QAction>
#include <QHBoxLayout>
#include <QMenu>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSpacerItem>
#include <QToolButton>
#include <QtAlgorithms>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

}

struct ResponsiveCommandBar::Item {
    QAbstractButton* button;
    Priority priority;
    QString fullText;
    QString overflowText;
    QString compactText;
    QAction* overflowAction;
};

struct ResponsiveCommandBar::AuxiliaryItem {
    QWidget* widget;
    Priority priority;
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
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(4);
    overflowButton_->setObjectName(objectName + QStringLiteral("Overflow"));
    overflowButton_->setText(text("更多命令"));
    overflowButton_->setToolTip(text("显示当前宽度下收起的命令"));
    overflowButton_->setAccessibleName(text("更多命令"));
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
    item->overflowText = button->toolTip().isEmpty() ? button->text() : button->toolTip();
    item->compactText = compactText;
    item->overflowAction = new QAction(item->overflowText, overflowMenu_);
    item->overflowAction->setCheckable(button->isCheckable());
    overflowMenu_->addAction(item->overflowAction);
    connect(item->overflowAction, &QAction::triggered, button, [button]() {
        button->click();
    });
    button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    items_.append(item);
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertWidget(overflowIndex >= 0 ? overflowIndex : layout_->count(), button);
    updateMode();
}

void ResponsiveCommandBar::addWidget(QWidget* widget, int stretch)
{
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertWidget(overflowIndex >= 0 ? overflowIndex : layout_->count(), widget, stretch);
}

void ResponsiveCommandBar::addAuxiliaryWidget(QWidget* widget, Priority priority,
                                              int stretch)
{
    AuxiliaryItem* item = new AuxiliaryItem;
    item->widget = widget;
    item->priority = priority;
    auxiliaryItems_.append(item);
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertWidget(overflowIndex >= 0 ? overflowIndex : layout_->count(), widget, stretch);
    updateMode();
}

void ResponsiveCommandBar::addStretch(int stretch)
{
    hasExplicitStretch_ = true;
    trailingSpacer_->changeSize(0, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    const int overflowIndex = layout_->indexOf(overflowButton_);
    layout_->insertStretch(overflowIndex >= 0 ? overflowIndex : layout_->count(), stretch);
}

QString ResponsiveCommandBar::modeForWidth(int logicalWidth)
{
    if (logicalWidth >= 1200) {
        return QStringLiteral("wide");
    }
    if (logicalWidth >= 960) {
        return QStringLiteral("compact");
    }
    return QStringLiteral("overflow");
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
        const bool buttonVisible = item->priority == Essential
            || (item->priority == Secondary
                && currentMode_ != QStringLiteral("overflow"))
            || (item->priority == WideOnly
                && currentMode_ == QStringLiteral("wide"));
        item->overflowAction->setEnabled(item->button->isEnabled());
        item->overflowAction->setVisible(!buttonVisible);
        if (item->button->isCheckable()) {
            item->overflowAction->setChecked(item->button->isChecked());
        }
    }
}

void ResponsiveCommandBar::updateMode()
{
    const int logicalWidth = window() ? window()->width() : width();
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
        const bool visible = item->priority == Essential
            || (item->priority == Secondary && mode != QStringLiteral("overflow"))
            || (item->priority == WideOnly && mode == QStringLiteral("wide"));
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
    for (AuxiliaryItem* item : auxiliaryItems_) {
        const bool visible = item->priority == Essential
            || (item->priority == Secondary && mode != QStringLiteral("overflow"))
            || (item->priority == WideOnly && mode == QStringLiteral("wide"));
        item->widget->setVisible(visible);
    }
    overflowButton_->setVisible(hasOverflow);
    syncOverflowActions();
}
