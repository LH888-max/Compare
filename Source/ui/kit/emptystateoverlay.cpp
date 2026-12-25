#include "emptystateoverlay.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

EmptyStateOverlay::EmptyStateOverlay(QWidget* parent)
    : QWidget(parent),
      iconBadge_(new QLabel(this)),
      titleLabel_(new QLabel(this)),
      descLabel_(new QLabel(this)),
      actionButton_(new QPushButton(this))
{
    setObjectName(QStringLiteral("emptyStateOverlay"));
    setProperty("bfcThemeAware", true);
    setAttribute(Qt::WA_StyledBackground, false);

    iconBadge_->setObjectName(QStringLiteral("emptyStateIconBadge"));
    iconBadge_->setFixedSize(52, 52);
    iconBadge_->setAlignment(Qt::AlignCenter);

    titleLabel_->setObjectName(QStringLiteral("emptyStateTitle"));
    titleLabel_->setProperty("role", QStringLiteral("strongTitle"));
    titleLabel_->setAlignment(Qt::AlignCenter);
    QFont tf = titleLabel_->font();
    tf.setPointSize(11);
    tf.setWeight(QFont::DemiBold);
    titleLabel_->setFont(tf);

    descLabel_->setObjectName(QStringLiteral("emptyStateDesc"));
    descLabel_->setProperty("role", QStringLiteral("mutedHint"));
    descLabel_->setAlignment(Qt::AlignCenter);
    descLabel_->setWordWrap(true);
    descLabel_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Minimum);
    descLabel_->setFixedWidth(360);

    actionButton_->setObjectName(QStringLiteral("emptyStateAction"));
    actionButton_->setAutoDefault(false);
    actionButton_->setVisible(false);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    outer->setSpacing(10);
    outer->addStretch(1);

    auto* iconRow = new QHBoxLayout;
    iconRow->addStretch(1);
    iconRow->addWidget(iconBadge_);
    iconRow->addStretch(1);
    outer->addLayout(iconRow);

    outer->addWidget(titleLabel_, 0, Qt::AlignHCenter);
    outer->addWidget(descLabel_, 0, Qt::AlignHCenter);

    auto* btnRow = new QHBoxLayout;
    btnRow->setContentsMargins(0, 6, 0, 0);
    btnRow->addStretch(1);
    btnRow->addWidget(actionButton_);
    btnRow->addStretch(1);
    outer->addLayout(btnRow);
    outer->addStretch(1);

    connect(actionButton_, &QPushButton::clicked, this, [this]() {
        if (actionCallback_) actionCallback_();
    });

    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    refreshVisuals();
}

void EmptyStateOverlay::setIcon(apptheme::IconId id)
{
    iconId_ = id;
    refreshVisuals();
}

void EmptyStateOverlay::setTitle(const QString& title)
{
    titleLabel_->setText(title);
    titleLabel_->setVisible(!title.isEmpty());
}

void EmptyStateOverlay::setDescription(const QString& description)
{
    descLabel_->setText(description);
    descLabel_->setVisible(!description.isEmpty());
    syncGeometryToHost();
}

void EmptyStateOverlay::setAction(const QString& text, std::function<void()> callback)
{
    actionCallback_ = std::move(callback);
    const bool hasAction = !text.isEmpty() && static_cast<bool>(actionCallback_);
    actionButton_->setText(text);
    actionButton_->setProperty("dialogPrimaryAction", hasAction);
    actionButton_->setVisible(hasAction);
    setAttribute(Qt::WA_TransparentForMouseEvents, !hasAction);
}

void EmptyStateOverlay::clearAction()
{
    actionCallback_ = nullptr;
    actionButton_->setProperty("dialogPrimaryAction", false);
    actionButton_->setVisible(false);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void EmptyStateOverlay::attachTo(QWidget* host)
{
    if (host_ == host) {
        return;
    }
    if (host_) {
        host_->removeEventFilter(this);
    }
    host_ = host;
    if (host_) {
        setParent(host_);
        host_->installEventFilter(this);
        syncGeometryToHost();
        raise();
    }
}

bool EmptyStateOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == host_ && event && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        syncGeometryToHost();
    }
    return QWidget::eventFilter(watched, event);
}

void EmptyStateOverlay::syncGeometryToHost()
{
    if (host_) {
        setGeometry(host_->rect());
    }
    if (descLabel_ && descLabel_->isVisible()) {
        const int avail = host_ ? (host_->width() - 64) : 380;
        const int descW = qBound(180, avail, 420);
        descLabel_->setFixedWidth(descW);
        const int descH = descLabel_->hasHeightForWidth()
            ? descLabel_->heightForWidth(descW)
            : descLabel_->sizeHint().height();
        descLabel_->setMinimumHeight(qMax(20, descH));
    }
}

void EmptyStateOverlay::refreshVisuals()
{
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const qreal dpr = devicePixelRatioF();
    iconBadge_->setPixmap(apptheme::renderIcon(
        apptheme::iconName(iconId_), QSize(24, 24), tk.textSecondary, dpr));
}

void EmptyStateOverlay::paintEvent(QPaintEvent*)
{
    refreshVisuals();
    if (!iconBadge_->isVisible()) {
        return;
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QColor backdrop = tk.surface;
    backdrop.setAlpha(dark ? 236 : 240);
    p.fillRect(rect(), backdrop);
    const QRectF badgeRect = QRectF(iconBadge_->geometry()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(tk.border, 1.0));
    p.setBrush(tk.sunken);
    p.drawRoundedRect(badgeRect, 14.0, 14.0);
}
