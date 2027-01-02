#include "homedropzone.h"

#include "apptheme.h"
#include "i18n.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

namespace {

class DropIconBadge final : public QLabel {
public:
    explicit DropIconBadge(QWidget* parent = nullptr)
        : QLabel(parent)
    {
        setFixedSize(44, 44);
        setAlignment(Qt::AlignCenter);
        setProperty("bfcThemeAware", true);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        painter.setPen(Qt::NoPen);
        painter.setBrush(tk.accentSoft);
        painter.drawRoundedRect(rect(), 12.0, 12.0);
        painter.end();
        QLabel::paintEvent(event);
    }
};

} // namespace

HomeDropZone::HomeDropZone(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("homeDropHint"));
    setAcceptDrops(true);
    setMinimumHeight(82);
    setMaximumHeight(112);
    setProperty("bfcThemeAware", true);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(20, 12, 20, 12);
    row->setSpacing(16);

    iconBadge_ = new DropIconBadge(this);
    row->addWidget(iconBadge_, 0, Qt::AlignVCenter);

    auto* textCol = new QVBoxLayout();
    textCol->setContentsMargins(0, 0, 0, 0);
    textCol->setSpacing(4);

    titleLabel_ = new QLabel(i18n::tr("拖放两个文件或文件夹即可开始比较"), this);
    titleLabel_->setProperty("homeDropTitle", true);
    titleLabel_->setWordWrap(true);
    titleLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    subtitleLabel_ = new QLabel(
        i18n::tr("自动识别文本、文件夹、表格、图像、归档与二进制格式 · Ctrl+K 唤出命令面板"),
        this);
    subtitleLabel_->setProperty("role", QStringLiteral("mutedHint"));
    subtitleLabel_->setWordWrap(true);
    subtitleLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    textCol->addWidget(titleLabel_);
    textCol->addWidget(subtitleLabel_);
    row->addLayout(textCol, 1);

    quickStartBtn_ = new QPushButton(i18n::tr("快速命令  Ctrl+K"), this);
    quickStartBtn_->setObjectName(QStringLiteral("homeDropQuickStartButton"));
    quickStartBtn_->setProperty("primaryAction", true);
    quickStartBtn_->setMinimumHeight(32);
    quickStartBtn_->setFocusPolicy(Qt::StrongFocus);
    quickStartBtn_->setAccessibleName(i18n::tr("快速开始比较"));
    connect(quickStartBtn_, &QPushButton::clicked, this, &HomeDropZone::quickStartRequested);
    row->addWidget(quickStartBtn_, 0, Qt::AlignVCenter);

    applyTheme();
}

void HomeDropZone::applyTheme()
{
    updateIconTile();
    if (titleLabel_) {
        titleLabel_->setProperty("dragActive", dragActive_);
        titleLabel_->style()->unpolish(titleLabel_);
        titleLabel_->style()->polish(titleLabel_);
    }
    update();
}

void HomeDropZone::updateIconTile()
{
    if (!iconBadge_) return;
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
    iconBadge_->setPixmap(apptheme::renderIcon(
        apptheme::iconName(apptheme::IconId::Upload), QSize(20, 20), tk.accent, dpr));
    iconBadge_->update();
}

void HomeDropZone::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    const qreal penWidth = dragActive_ ? 2.0 : 1.0;
    const QRectF r = QRectF(rect()).adjusted(penWidth, penWidth, -penWidth, -penWidth);

    painter.setPen(Qt::NoPen);
    painter.setBrush(dragActive_ ? tk.accentSoft : tk.surface);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 13.0, 13.0);

    QPen borderPen(dragActive_ ? tk.accent : tk.borderStrong, penWidth);
    borderPen.setStyle(Qt::CustomDashLine);
    borderPen.setDashPattern({6.0, 5.0});
    borderPen.setCapStyle(Qt::RoundCap);
    painter.setPen(borderPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(r, 12.0, 12.0);
}

void HomeDropZone::dragEnterEvent(QDragEnterEvent* event)
{
    if (event && event->mimeData() && event->mimeData()->hasUrls()) {
        dragActive_ = true;
        applyTheme();
        event->acceptProposedAction();
        return;
    }
    if (event) event->ignore();
}

void HomeDropZone::dragMoveEvent(QDragMoveEvent* event)
{
    if (event && event->mimeData() && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    if (event) event->ignore();
}

void HomeDropZone::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    dragActive_ = false;
    applyTheme();
}

void HomeDropZone::dropEvent(QDropEvent* event)
{
    dragActive_ = false;
    applyTheme();
    if (!event || !event->mimeData() || !event->mimeData()->hasUrls()) {
        if (event) event->ignore();
        return;
    }
    QVariantList list;
    const QList<QUrl> urls = event->mimeData()->urls();
    list.reserve(urls.size());
    for (const QUrl& u : urls) {
        list.append(QVariant::fromValue(u));
    }
    event->acceptProposedAction();
    emit urlsDropped(list);
}
