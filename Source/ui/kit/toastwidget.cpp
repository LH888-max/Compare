#include "toastwidget.h"
#include "apptheme.h"
#include "i18n.h"

#include <QEasingCurve>
#include <QEnterEvent>
#include <QEvent>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>

ToastWidget::ToastWidget(QWidget* parent)
    : QFrame(parent),
      messageLabel_(new QLabel(this)),
      actionButton_(new QPushButton(this)),
      closeButton_(new QToolButton(this)),
      timer_(new QTimer(this))
{
    setObjectName(QStringLiteral("compareToast"));
    setProperty("bfcThemeAware", true);
    setFrameShape(QFrame::NoFrame);
    setMaximumWidth(520);

    messageLabel_->setObjectName(QStringLiteral("compareToastMessage"));
    messageLabel_->setWordWrap(true);
    messageLabel_->setMaximumWidth(400);

    actionButton_->setObjectName(QStringLiteral("compareToastAction"));
    actionButton_->setProperty("compactAction", true);
    actionButton_->setVisible(false);

    closeButton_->setObjectName(QStringLiteral("compareToastClose"));
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close, apptheme::tokens(apptheme::isDark()).textPrimary));
    closeButton_->setIconSize(QSize(12, 12));
    closeButton_->setAutoRaise(true);
    closeButton_->setFixedSize(22, 22);
    closeButton_->setToolTip(i18n::tr("关闭提示"));

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(12, 7, 8, 7);
    row->setSpacing(8);
    row->addWidget(messageLabel_, 1);
    row->addWidget(actionButton_);
    row->addWidget(closeButton_);

    timer_->setSingleShot(true);
    shadowEffect_ = new QGraphicsDropShadowEffect(this);
    shadowEffect_->setBlurRadius(20);
    shadowEffect_->setOffset(0, 4);
    updateShadowColor();
    setGraphicsEffect(shadowEffect_);

    showAnim_ = new QPropertyAnimation(this, "pos", this);
    showAnim_->setDuration(140);
    showAnim_->setEasingCurve(QEasingCurve::OutCubic);

    connect(timer_, &QTimer::timeout, this, &ToastWidget::dismiss);
    connect(closeButton_, &QToolButton::clicked, this, &ToastWidget::dismiss);
    connect(actionButton_, &QPushButton::clicked, this, [this]() {
        auto cb = std::move(actionCallback_);
        dismiss();
        if (cb) cb();
    });
    hide();
}

void ToastWidget::changeEvent(QEvent* event)
{
    QFrame::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        updateShadowColor();
        if (closeButton_) closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close, apptheme::tokens(apptheme::isDark()).textPrimary));
    }
}

void ToastWidget::enterEvent(QEnterEvent* event)
{
    QFrame::enterEvent(event);
    if (timer_ && timer_->isActive()) {
        pausedRemainingMs_ = qMax(800, timer_->remainingTime());
        timer_->stop();
    }
}

void ToastWidget::leaveEvent(QEvent* event)
{
    QFrame::leaveEvent(event);
    if (timer_ && pausedRemainingMs_ > 0 && isVisible()) {
        timer_->start(pausedRemainingMs_);
        pausedRemainingMs_ = 0;
    }
}

void ToastWidget::updateShadowColor()
{
    if (!shadowEffect_) return;
    shadowEffect_->setColor(apptheme::tokens(apptheme::isDark()).shadow);
}

QPoint ToastWidget::targetPosition() const
{
    QWidget* host = parentWidget();
    if (!host) return QPoint(0, 0);
    const int margin = 16;
    const int bottomOffset = 72;
    const int x = qMax(margin, host->width() - width() - margin);
    const int y = qMax(margin, host->height() - height() - bottomOffset);
    return QPoint(x, y);
}

void ToastWidget::showMessage(const QString& message,
                              const QString& actionText,
                              std::function<void()> onAction,
                              int durationMs)
{
    messageLabel_->setText(message);
    actionCallback_ = std::move(onAction);
    const bool hasAction = !actionText.trimmed().isEmpty() && static_cast<bool>(actionCallback_);
    actionButton_->setText(actionText);
    actionButton_->setVisible(hasAction);
    messageLabel_->setMaximumWidth(hasAction ? 330 : 420);
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close, apptheme::tokens(apptheme::isDark()).textPrimary));
    updateShadowColor();

    if (QLayout* lay = layout()) {
        lay->activate();
    }
    adjustSize();
    const QPoint endPos = targetPosition();
    if (showAnim_) showAnim_->stop();
    const bool allowAnim = QGuiApplication::platformName() != QLatin1String("offscreen");
    if (allowAnim && showAnim_) {
        move(endPos.x(), endPos.y() + 8);
        show();
        raise();
        showAnim_->setStartValue(pos());
        showAnim_->setEndValue(endPos);
        showAnim_->start();
    } else {
        move(endPos);
        show();
        raise();
    }
    pausedRemainingMs_ = 0;
    if (durationMs > 0) {
        timer_->start(durationMs);
    } else {
        timer_->stop();
    }
}

void ToastWidget::dismiss()
{
    if (showAnim_) showAnim_->stop();
    pausedRemainingMs_ = 0;
    timer_->stop();
    actionCallback_ = {};
    hide();
}

void ToastWidget::reposition()
{
    QWidget* host = parentWidget();
    if (!host) return;
    if (showAnim_) showAnim_->stop();
    adjustSize();
    move(targetPosition());
}

QString ToastWidget::currentMessage() const
{
    return messageLabel_ ? messageLabel_->text() : QString();
}

void ToastWidget::showToast(QWidget* host, const QString& message, int durationMs)
{
    if (!host || message.trimmed().isEmpty()) return;
    QWidget* top = host->window();
    if (!top) top = host;
    ToastWidget* toast = top->findChild<ToastWidget*>();
    if (!toast) {
        toast = new ToastWidget(top);
    }
    toast->showMessage(message, QString(), {}, durationMs);
}
