#include "titlebar.h"

#include "apptheme.h"
#include "i18n.h"

#include <QApplication>
#include <QEnterEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QTabBar>
#include <QToolButton>

namespace {


class CaptionButton final : public QToolButton {
public:
    enum Kind {
        Minimize,
        Maximize,
        Close
    };

    CaptionButton(Kind kind, QWidget* parent)
        : QToolButton(parent),
          kind_(kind)
    {
        setFixedSize(44, 42);
        setAutoRaise(false);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);
    }

    void setDark(bool dark)
    {
        if (dark_ != dark) {
            dark_ = dark;
            update();
        }
    }

    void setMaximized(bool maximized)
    {
        if (maximized_ != maximized) {
            maximized_ = maximized;
            setToolTip(maximized ? i18n::tr("向下还原") : i18n::tr("最大化"));
            setAccessibleName(setTitleText());
            update();
        }
    }

    void setExtHovered(bool hovered)
    {
        if (extHovered_ != hovered) {
            extHovered_ = hovered;
            update();
        }
    }

    void setExtPressed(bool pressed)
    {
        if (extPressed_ != pressed) {
            extPressed_ = pressed;
            update();
        }
    }

protected:
    void enterEvent(QEnterEvent* event) override
    {
        hovered_ = true;
        update();
        QToolButton::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        hovered_ = false;
        update();
        QToolButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);

        const apptheme::Tokens tk = apptheme::tokens(dark_);
        const bool hovered = hovered_ || extHovered_;
        const bool pressed = isDown() || extPressed_;

        QColor bg(Qt::transparent);
        QColor fg = tk.textPrimary;
        if (kind_ == Close) {
            if (pressed) {
                bg = tk.dangerText;
                fg = Qt::white;
            } else if (hovered) {
                bg = tk.danger;
                fg = Qt::white;
            }
        } else {
            if (pressed) {
                bg = tk.borderStrong;
            } else if (hovered) {
                bg = tk.border;
            }
        }
        if (bg.alpha() > 0) {
            painter.fillRect(rect(), bg);
        }

        const QPoint c = rect().center();
        QPen pen(fg, 1.15);
        pen.setCapStyle(Qt::SquareCap);
        pen.setJoinStyle(Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);

        if (kind_ == Minimize) {
            painter.drawLine(c.x() - 5, c.y(), c.x() + 5, c.y());
            return;
        }
        if (kind_ == Maximize) {
            if (maximized_) {
                painter.drawRect(c.x() - 5, c.y() - 3, 8, 8);
                painter.drawLine(c.x() - 3, c.y() - 5, c.x() + 5, c.y() - 5);
                painter.drawLine(c.x() + 5, c.y() - 5, c.x() + 5, c.y() + 3);
            } else {
                painter.drawRect(c.x() - 5, c.y() - 5, 10, 10);
            }
            return;
        }

        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.drawLine(QPointF(c.x() - 4.5, c.y() - 4.5), QPointF(c.x() + 4.5, c.y() + 4.5));
        painter.drawLine(QPointF(c.x() + 4.5, c.y() - 4.5), QPointF(c.x() - 4.5, c.y() + 4.5));
    }

private:
    QString setTitleText() const
    {
        if (kind_ == Minimize) {
            return i18n::tr("最小化");
        }
        if (kind_ == Maximize) {
            return maximized_ ? i18n::tr("向下还原") : i18n::tr("最大化");
        }
        return i18n::tr("关闭");
    }

    Kind kind_;
    bool dark_ = false;
    bool maximized_ = false;
    bool hovered_ = false;
    bool extHovered_ = false;
    bool extPressed_ = false;
};

} // namespace

TitleBar::TitleBar(QTabBar* tabs, QWidget* parent)
    : QWidget(parent),
      brandIcon_(new QLabel(this)),
      menuButton_(new QToolButton(this)),
      homeButton_(new QToolButton(this)),
      tabs_(tabs),
      addButton_(new QToolButton(this)),
      searchButton_(new QToolButton(this)),
      themeButton_(new QToolButton(this)),
      minButton_(new CaptionButton(CaptionButton::Minimize, this)),
      maxButton_(new CaptionButton(CaptionButton::Maximize, this)),
      closeButton_(new CaptionButton(CaptionButton::Close, this)),
      dark_(apptheme::isDark())
{
    setObjectName(QStringLiteral("mainTitleBar"));
    setFixedHeight(42);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    brandIcon_->setObjectName(QStringLiteral("titleBrandIcon"));
    brandIcon_->setFixedSize(18, 18);
    const QIcon appIcon = (qApp && !qApp->windowIcon().isNull())
        ? qApp->windowIcon()
        : QIcon(QStringLiteral(":/app/app_icon.ico"));
    brandIcon_->setPixmap(appIcon.pixmap(18, 18));
    brandIcon_->setScaledContents(true);
    brandIcon_->setAttribute(Qt::WA_TransparentForMouseEvents);

    menuButton_->setObjectName(QStringLiteral("mainMenuButton"));
    menuButton_->setFixedSize(28, 28);
    menuButton_->setIconSize(QSize(16, 16));
    menuButton_->setPopupMode(QToolButton::InstantPopup);
    menuButton_->setToolTip(i18n::tr("主菜单"));
    menuButton_->setAccessibleName(i18n::tr("主菜单"));

    homeButton_->setObjectName(QStringLiteral("homeTabButton"));
    homeButton_->setText(i18n::tr("主页"));
    homeButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    homeButton_->setIconSize(QSize(14, 14));
    homeButton_->setCheckable(true);
    homeButton_->setChecked(true);
    homeButton_->setFixedHeight(30);
    homeButton_->setToolTip(i18n::tr("返回主页"));
    homeButton_->setAccessibleName(i18n::tr("主页"));
    homeButton_->setAccessibleDescription(i18n::tr("切换到 Compare 主页与最近会话列表"));

    if (tabs_) {
        tabs_->setParent(this);
        tabs_->setFixedHeight(32);
        tabs_->setUsesScrollButtons(true);
        tabs_->setElideMode(Qt::ElideRight);
        tabs_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    }

    addButton_->setObjectName(QStringLiteral("newTabButton"));
    addButton_->setFixedSize(28, 28);
    addButton_->setIconSize(QSize(14, 14));
    addButton_->setPopupMode(QToolButton::InstantPopup);
    addButton_->setToolTip(i18n::tr("新建比较会话"));
    addButton_->setAccessibleName(i18n::tr("新建会话"));

    searchButton_->setObjectName(QStringLiteral("titleSearchButton"));
    searchButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    searchButton_->setIconSize(QSize(13, 13));
    searchButton_->setFixedHeight(26);
    searchButton_->setToolTip(i18n::tr("命令面板与快速跳转 (Ctrl+K)"));
    searchButton_->setAccessibleName(i18n::tr("命令面板"));
    searchButton_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    themeButton_->setObjectName(QStringLiteral("titleThemeButton"));
    themeButton_->setFixedSize(28, 28);
    themeButton_->setIconSize(QSize(15, 15));
    themeButton_->setToolTip(i18n::tr("切换主题模式（跟随系统 / 浅色 / 深色）"));
    themeButton_->setAccessibleName(i18n::tr("切换主题"));

    minButton_->setObjectName(QStringLiteral("titleMinButton"));
    minButton_->setToolTip(i18n::tr("最小化"));
    minButton_->setAccessibleName(i18n::tr("最小化"));
    maxButton_->setObjectName(QStringLiteral("titleMaxButton"));
    maxButton_->setToolTip(i18n::tr("最大化"));
    maxButton_->setAccessibleName(i18n::tr("最大化"));
    closeButton_->setObjectName(QStringLiteral("titleCloseButton"));
    closeButton_->setToolTip(i18n::tr("关闭"));
    closeButton_->setAccessibleName(i18n::tr("关闭"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(brandIcon_, 0, Qt::AlignVCenter);
    layout->addSpacing(4);
    layout->addWidget(menuButton_, 0, Qt::AlignVCenter);
    layout->addSpacing(4);
    layout->addWidget(homeButton_, 0, Qt::AlignVCenter);
    if (tabs_) {
        layout->addWidget(tabs_, 0, Qt::AlignVCenter);
    }
    layout->addWidget(addButton_, 0, Qt::AlignVCenter);
    layout->addSpacing(12);
    layout->addStretch(1);
    layout->addWidget(searchButton_, 0, Qt::AlignVCenter);
    layout->addSpacing(2);
    layout->addWidget(themeButton_, 0, Qt::AlignVCenter);
    layout->addSpacing(4);
    layout->addWidget(minButton_, 0, Qt::AlignVCenter);
    layout->addWidget(maxButton_, 0, Qt::AlignVCenter);
    layout->addWidget(closeButton_, 0, Qt::AlignVCenter);

    connect(homeButton_, &QToolButton::clicked, this, &TitleBar::homeClicked);
    connect(searchButton_, &QToolButton::clicked, this, &TitleBar::searchClicked);
    connect(themeButton_, &QToolButton::clicked, this, &TitleBar::themeToggled);
    connect(minButton_, &QToolButton::clicked, this, &TitleBar::minClicked);
    connect(maxButton_, &QToolButton::clicked, this, &TitleBar::maxClicked);
    connect(closeButton_, &QToolButton::clicked, this, &TitleBar::closeClicked);

    refreshIcons();
    syncSearchLabel();
}

TitleBar::HitZone TitleBar::hitTestLocal(const QPoint& pos) const
{
    if (!rect().contains(pos)) {
        return HitZone::Client;
    }
    if (maxButton_->isVisible() && maxButton_->geometry().contains(pos)) {
        return HitZone::MaxButton;
    }
    for (QToolButton* button : {menuButton_, homeButton_, addButton_,
                                searchButton_, themeButton_, minButton_, closeButton_}) {
        if (button->isVisible() && button->geometry().contains(pos)) {
            return HitZone::Client;
        }
    }
    if (tabs_ && tabs_->isVisible() && tabs_->geometry().contains(pos)) {
        const QPoint tabPos = pos - tabs_->pos();
        if (tabs_->tabAt(tabPos) >= 0 || tabs_->childAt(tabPos) != nullptr) {
            return HitZone::Client;
        }
    }
    return HitZone::Caption;
}

void TitleBar::setHomeActive(bool active)
{
    homeButton_->setChecked(active);
}

void TitleBar::setDark(bool dark)
{
    dark_ = dark;
    static_cast<CaptionButton*>(minButton_)->setDark(dark);
    static_cast<CaptionButton*>(maxButton_)->setDark(dark);
    static_cast<CaptionButton*>(closeButton_)->setDark(dark);
    refreshIcons();
}

void TitleBar::setMaximized(bool maximized)
{
    static_cast<CaptionButton*>(maxButton_)->setMaximized(maximized);
}

void TitleBar::setMaxHovered(bool hovered)
{
    static_cast<CaptionButton*>(maxButton_)->setExtHovered(hovered);
}

void TitleBar::setMaxPressed(bool pressed)
{
    static_cast<CaptionButton*>(maxButton_)->setExtPressed(pressed);
}

void TitleBar::refreshIcons()
{
    menuButton_->setIcon(apptheme::icon(apptheme::IconId::Menu));
    homeButton_->setIcon(apptheme::icon(apptheme::IconId::Home));
    addButton_->setIcon(apptheme::icon(apptheme::IconId::Plus));
    searchButton_->setIcon(apptheme::icon(apptheme::IconId::Search));
    themeButton_->setIcon(apptheme::icon(dark_ ? apptheme::IconId::Sun : apptheme::IconId::Moon));
}

void TitleBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    syncSearchLabel();
}

void TitleBar::syncSearchLabel()
{
    searchButton_->setText(width() >= 920 ? i18n::tr("搜索  Ctrl+K") : QStringLiteral("Ctrl+K"));
    if (tabs_ && width() > 0) {
        const int reserved = 12 + 18 + 4 + 28 + 4 + homeButton_->sizeHint().width()
            + addButton_->width() + 12 + searchButton_->sizeHint().width() + 2
            + themeButton_->width() + 4 + minButton_->width()
            + maxButton_->width() + closeButton_->width() + 32;
        tabs_->setMaximumWidth(qMax(120, width() - reserved));
    }
}
