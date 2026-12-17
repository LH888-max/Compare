#include "toastwidget.h"
#include "apptheme.h"

#include <QHBoxLayout>
#include <QLabel>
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
    setFrameShape(QFrame::StyledPanel);
    setMaximumWidth(460);

    messageLabel_->setObjectName(QStringLiteral("compareToastMessage"));
    messageLabel_->setWordWrap(false);

    actionButton_->setObjectName(QStringLiteral("compareToastAction"));
    actionButton_->setProperty("compactAction", true);
    actionButton_->setVisible(false);

    closeButton_->setObjectName(QStringLiteral("compareToastClose"));
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton_->setIconSize(QSize(12, 12));
    closeButton_->setAutoRaise(true);
    closeButton_->setFixedSize(22, 22);
    closeButton_->setToolTip(QString::fromUtf8("关闭提示"));

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(12, 7, 8, 7);
    row->setSpacing(8);
    row->addWidget(messageLabel_, 1);
    row->addWidget(actionButton_);
    row->addWidget(closeButton_);

    timer_->setSingleShot(true);
    connect(timer_, &QTimer::timeout, this, &ToastWidget::dismiss);
    connect(closeButton_, &QToolButton::clicked, this, &ToastWidget::dismiss);
    connect(actionButton_, &QPushButton::clicked, this, [this]() {
        auto cb = std::move(actionCallback_);
        dismiss();
        if (cb) cb();
    });
    hide();
}

void ToastWidget::showMessage(const QString& message,
                              const QString& actionText,
                              std::function<void()> onAction,
                              int durationMs)
{
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    setStyleSheet(QStringLiteral(
        "QFrame#compareToast { background: %1; border: 1px solid %2; border-radius: 8px; }")
        .arg(tk.elevated.name(), tk.borderStrong.name()));

    messageLabel_->setText(message);
    actionCallback_ = std::move(onAction);
    const bool hasAction = !actionText.trimmed().isEmpty() && static_cast<bool>(actionCallback_);
    actionButton_->setText(actionText);
    actionButton_->setVisible(hasAction);
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));

    adjustSize();
    reposition();
    show();
    raise();
    if (durationMs > 0) {
        timer_->start(durationMs);
    } else {
        timer_->stop();
    }
}

void ToastWidget::dismiss()
{
    timer_->stop();
    actionCallback_ = {};
    hide();
}

void ToastWidget::reposition()
{
    QWidget* host = parentWidget();
    if (!host) return;
    adjustSize();
    const int margin = 16;
    const int bottomOffset = 34;
    const int x = qMax(margin, host->width() - width() - margin);
    const int y = qMax(margin, host->height() - height() - bottomOffset);
    move(x, y);
}

QString ToastWidget::currentMessage() const
{
    return messageLabel_ ? messageLabel_->text() : QString();
}
