#include "persistentalertstack.h"

#include "apptheme.h"
#include "i18n.h"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

PersistentAlertStack::PersistentAlertStack(QWidget* parent)
    : QWidget(parent),
      layout_(new QVBoxLayout(this))
{
    setObjectName(QStringLiteral("persistentAlertStack"));
    setProperty("bfcThemeAware", true);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(0);
    hide();
}

void PersistentAlertStack::showBanner(const QString& id,
                                      const QString& message,
                                      const QString& primaryActionText,
                                      std::function<void()> primaryAction,
                                      const QString& secondaryActionText,
                                      std::function<void()> secondaryAction,
                                      Severity severity)
{
    const QString key = id.trimmed();
    if (key.isEmpty() || message.trimmed().isEmpty()) return;

    auto it = entries_.find(key);
    if (it == entries_.end()) {
        Entry entry;
        entry.frame = new QFrame(this);
        entry.frame->setObjectName(QStringLiteral("persistentAlertBanner_") + key);
        entry.frame->setFrameShape(QFrame::NoFrame);
        auto* row = new QHBoxLayout(entry.frame);
        row->setContentsMargins(12, 6, 10, 6);
        row->setSpacing(8);

        entry.messageLabel = new QLabel(entry.frame);
        entry.messageLabel->setObjectName(QStringLiteral("persistentAlertMessage_") + key);
        entry.messageLabel->setWordWrap(true);
        entry.messageLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

        entry.secondaryBtn = new QPushButton(entry.frame);
        entry.secondaryBtn->setObjectName(QStringLiteral("persistentAlertSecondary_") + key);
        entry.secondaryBtn->setProperty("compactAction", true);

        entry.primaryBtn = new QPushButton(entry.frame);
        entry.primaryBtn->setObjectName(QStringLiteral("persistentAlertPrimary_") + key);
        entry.primaryBtn->setProperty("compactAction", true);
        entry.primaryBtn->setProperty("primaryAction", true);

        entry.closeBtn = new QToolButton(entry.frame);
        entry.closeBtn->setObjectName(QStringLiteral("persistentAlertClose_") + key);
        entry.closeBtn->setAutoRaise(true);
        entry.closeBtn->setIconSize(QSize(12, 12));
        entry.closeBtn->setFixedSize(22, 22);
        entry.closeBtn->setToolTip(i18n::tr("关闭此提示"));

        row->addWidget(entry.messageLabel, 1);
        row->addWidget(entry.secondaryBtn, 0, Qt::AlignVCenter);
        row->addWidget(entry.primaryBtn, 0, Qt::AlignVCenter);
        row->addWidget(entry.closeBtn, 0, Qt::AlignVCenter);

        connect(entry.primaryBtn, &QPushButton::clicked, this, [this, key]() {
            auto found = entries_.find(key);
            if (found == entries_.end()) return;
            auto cb = found->primaryCallback;
            if (cb) cb();
        });
        connect(entry.secondaryBtn, &QPushButton::clicked, this, [this, key]() {
            auto found = entries_.find(key);
            if (found == entries_.end()) return;
            auto cb = found->secondaryCallback;
            if (cb) cb();
        });
        connect(entry.closeBtn, &QToolButton::clicked, this, [this, key]() {
            dismissBanner(key);
        });

        layout_->addWidget(entry.frame);
        it = entries_.insert(key, std::move(entry));
    }

    Entry& entry = it.value();
    entry.messageLabel->setText(message);
    entry.primaryCallback = std::move(primaryAction);
    entry.secondaryCallback = std::move(secondaryAction);

    const bool hasPrimary = !primaryActionText.trimmed().isEmpty() && static_cast<bool>(entry.primaryCallback);
    entry.primaryBtn->setText(primaryActionText);
    entry.primaryBtn->setVisible(hasPrimary);

    const bool hasSecondary = !secondaryActionText.trimmed().isEmpty() && static_cast<bool>(entry.secondaryCallback);
    entry.secondaryBtn->setText(secondaryActionText);
    entry.secondaryBtn->setVisible(hasSecondary);

    entry.frame->setProperty("externalChangeBanner", severity != Severity::Danger);
    entry.frame->setProperty("role", severity == Severity::Danger ? QStringLiteral("dangerBanner") : QString());
    if (QStyle* st = entry.frame->style()) {
        st->unpolish(entry.frame);
        st->polish(entry.frame);
    }
    refreshIcons();
    entry.frame->show();
    updateContainerVisibility();
}

void PersistentAlertStack::dismissBanner(const QString& id)
{
    auto it = entries_.find(id.trimmed());
    if (it == entries_.end()) return;
    if (it->frame) {
        layout_->removeWidget(it->frame);
        it->frame->hide();
        it->frame->deleteLater();
    }
    entries_.erase(it);
    updateContainerVisibility();
}

bool PersistentAlertStack::hasBanner(const QString& id) const
{
    return entries_.contains(id.trimmed());
}

void PersistentAlertStack::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        refreshIcons();
    }
}

void PersistentAlertStack::refreshIcons()
{
    const QColor fg = apptheme::tokens(apptheme::isDark()).textPrimary;
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->closeBtn) {
            it->closeBtn->setIcon(apptheme::icon(apptheme::IconId::Close, fg));
        }
    }
}

void PersistentAlertStack::updateContainerVisibility()
{
    setVisible(!entries_.isEmpty());
}
