#include "appleproxystyle.h"

#include "apptheme.h"
#include "apptheme_internal.h"

#include <QDialogButtonBox>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QStyleFactory>
#include <QStyleOptionMenuItem>
#include <QStyleOptionProgressBar>

namespace apptheme {

namespace {

constexpr int kMenuHMargin = 5;
constexpr int kMenuVMargin = 5;
constexpr int kPillInsetX = 4;
constexpr int kPillInsetY = 1;
constexpr int kPillRadius = 6;
constexpr int kIconSize = 15;

void splitMenuText(const QString& raw, QString* labelOut, QString* shortcutOut)
{
    const qsizetype tabIdx = raw.indexOf(QLatin1Char('\t'));
    QString label = (tabIdx >= 0) ? raw.left(tabIdx) : raw;
    QString shortcut = (tabIdx >= 0) ? raw.mid(tabIdx + 1) : QString();
    // Strip single '&' mnemonics while keeping '&&' literal ampersands.
    QString clean;
    clean.reserve(label.size());
    for (qsizetype i = 0; i < label.size(); ++i) {
        if (label.at(i) == QLatin1Char('&')) {
            if (i + 1 < label.size() && label.at(i + 1) == QLatin1Char('&')) {
                clean.append(QLatin1Char('&'));
                ++i;
            }
            continue;
        }
        clean.append(label.at(i));
    }
    if (labelOut) *labelOut = clean;
    if (shortcutOut) *shortcutOut = shortcut;
}

void drawChevronRight(QPainter* painter, const QPointF& center, const QColor& color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    QPainterPath path;
    path.moveTo(center.x() - 2.0, center.y() - 3.6);
    path.lineTo(center.x() + 1.8, center.y());
    path.lineTo(center.x() - 2.0, center.y() + 3.6);
    painter->drawPath(path);
    painter->restore();
}

void drawCheckMark(QPainter* painter, const QRectF& rect, const QColor& color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    const QPointF c = rect.center();
    QPainterPath path;
    path.moveTo(c.x() - 4.2, c.y() + 0.2);
    path.lineTo(c.x() - 1.3, c.y() + 3.2);
    path.lineTo(c.x() + 4.4, c.y() - 3.2);
    painter->drawPath(path);
    painter->restore();
}

bool usesNativeWin11MenuFrame()
{
#ifdef Q_OS_WIN
    return detail::windowsBuildNumber() >= 22000;
#else
    return false;
#endif
}

} // namespace

AppleProxyStyle::AppleProxyStyle()
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
}

int AppleProxyStyle::pixelMetric(PixelMetric metric,
                                 const QStyleOption* option,
                                 const QWidget* widget) const
{
    switch (metric) {
    case PM_MenuPanelWidth:
        return usesNativeWin11MenuFrame() ? 0 : 1;
    case PM_MenuHMargin:
        return kMenuHMargin;
    case PM_MenuVMargin:
        return kMenuVMargin;
    case PM_SubMenuOverlap:
        return -4;
    case PM_SmallIconSize:
        if (qobject_cast<const QMenu*>(widget)) {
            return kIconSize;
        }
        break;
    default:
        break;
    }
    return QProxyStyle::pixelMetric(metric, option, widget);
}

int AppleProxyStyle::styleHint(StyleHint hint,
                               const QStyleOption* option,
                               const QWidget* widget,
                               QStyleHintReturn* returnData) const
{
    switch (hint) {
    case SH_Menu_SubMenuPopupDelay:
        return 95;
    case SH_Menu_SloppySubMenus:
        return 1;
    case SH_Menu_MouseTracking:
        return 1;
    case SH_ComboBox_Popup:
        return 0;
    case SH_DialogButtonLayout:
        return QDialogButtonBox::MacLayout;
    default:
        break;
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

QSize AppleProxyStyle::sizeFromContents(ContentsType type,
                                        const QStyleOption* option,
                                        const QSize& contentsSize,
                                        const QWidget* widget) const
{
    if (type == CT_MenuItem) {
        if (const auto* opt = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
            if (opt->menuItemType == QStyleOptionMenuItem::Separator) {
                return QSize(qMax(120, contentsSize.width()), opt->text.isEmpty() ? 9 : 24);
            }
            QString label;
            QString shortcut;
            splitMenuText(opt->text, &label, &shortcut);
            const QFontMetrics fm = opt->fontMetrics;
            const bool hasGutter = opt->menuHasCheckableItems || opt->maxIconWidth > 0;
            const int leftGutter = hasGutter ? 28 : 10;
            const int labelW = fm.horizontalAdvance(label);
            const int shortcutW = shortcut.isEmpty() ? 0 : fm.horizontalAdvance(shortcut);
            const int shortcutGap = shortcut.isEmpty() ? 0 : 26;
            const bool isSub = (opt->menuItemType == QStyleOptionMenuItem::SubMenu);
            const int rightPad = isSub ? 28 : 14;
            const int totalW = kPillInsetX * 2 + leftGutter + labelW + shortcutGap + shortcutW + rightPad;
            const int totalH = qMax(28, fm.height() + 10);
            return QSize(qMax(148, totalW), totalH);
        }
    }
    return QProxyStyle::sizeFromContents(type, option, contentsSize, widget);
}

void AppleProxyStyle::drawPrimitive(PrimitiveElement element,
                                    const QStyleOption* option,
                                    QPainter* painter,
                                    const QWidget* widget) const
{
    if (element == PE_PanelMenu) {
        const Tokens tk = tokens(isDark());
        painter->fillRect(option->rect, tk.elevated);
        return;
    }
    if (element == PE_FrameMenu) {
        if (!usesNativeWin11MenuFrame()) {
            const Tokens tk = tokens(isDark());
            painter->save();
            painter->setPen(QPen(tk.borderStrong, 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
            painter->restore();
        }
        return;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void AppleProxyStyle::drawControl(ControlElement element,
                                  const QStyleOption* option,
                                  QPainter* painter,
                                  const QWidget* widget) const
{
    if (element == CE_ProgressBarLabel) {
        if (const auto* pb = qstyleoption_cast<const QStyleOptionProgressBar*>(option)) {
            if (!pb->text.isEmpty() && pb->textVisible) {
                const qint64 span = static_cast<qint64>(pb->maximum) - static_cast<qint64>(pb->minimum);
                const double ratio = (span > 0)
                    ? static_cast<double>(static_cast<qint64>(pb->progress) - static_cast<qint64>(pb->minimum))
                          / static_cast<double>(span)
                    : 0.0;
                const Tokens tk = tokens(isDark());
                painter->save();
                painter->setFont(pb->fontMetrics.height() > 0 ? painter->font() : QFont());
                painter->setPen(ratio >= 0.45 ? QColor(Qt::white) : tk.textPrimary);
                painter->drawText(pb->rect, Qt::AlignCenter | Qt::TextSingleLine, pb->text);
                painter->restore();
                return;
            }
        }
    }
    if (element == CE_MenuEmptyArea) {
        const Tokens tk = tokens(isDark());
        painter->fillRect(option->rect, tk.elevated);
        return;
    }
    if (element == CE_MenuItem) {
        const auto* opt = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
        if (!opt) {
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }
        const bool dark = isDark();
        const Tokens tk = tokens(dark);
        const QRect r = opt->rect;

        painter->save();
        painter->fillRect(r, tk.elevated);

        if (opt->menuItemType == QStyleOptionMenuItem::Separator) {
            const int y = r.center().y();
            painter->setPen(QPen(tk.border, 1.0));
            painter->drawLine(r.left() + 12, y, r.right() - 12, y);
            painter->restore();
            return;
        }

        const bool enabled = opt->state.testFlag(State_Enabled);
        const bool selected = enabled && opt->state.testFlag(State_Selected);
        const QRect pillRect = r.adjusted(kPillInsetX, kPillInsetY, -kPillInsetX, -kPillInsetY);

        if (selected) {
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(tk.accentFill);
            painter->drawRoundedRect(pillRect, kPillRadius, kPillRadius);
        }

        const QColor textColor = selected
            ? QColor(Qt::white)
            : (enabled ? tk.textPrimary : tk.textDisabled);
        const QColor shortcutColor = selected
            ? QColor(255, 255, 255, 220)
            : (enabled ? tk.textSecondary : tk.textDisabled);
        const QColor chevronColor = selected
            ? QColor(Qt::white)
            : (enabled ? tk.textSecondary : tk.textDisabled);

        const bool hasGutter = opt->menuHasCheckableItems || opt->maxIconWidth > 0;
        int textLeft = pillRect.left() + 10;
        if (hasGutter) {
            const QRect iconRect(pillRect.left() + 8,
                                 pillRect.center().y() - kIconSize / 2,
                                 kIconSize, kIconSize);
            if (!opt->icon.isNull()) {
                const QIcon::Mode iconMode = !enabled
                    ? QIcon::Disabled
                    : (selected ? QIcon::Selected : QIcon::Normal);
                const QIcon::State iconState = opt->checked ? QIcon::On : QIcon::Off;
                const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
                const QPixmap pm = opt->icon.pixmap(QSize(kIconSize, kIconSize), dpr, iconMode, iconState);
                if (!pm.isNull()) {
                    painter->drawPixmap(iconRect, pm);
                }
            } else if (opt->checkType != QStyleOptionMenuItem::NotCheckable && opt->checked) {
                drawCheckMark(painter, iconRect, selected ? QColor(Qt::white) : tk.accent);
            }
            textLeft = pillRect.left() + 28;
        }

        int textRight = pillRect.right() - 10;
        if (opt->menuItemType == QStyleOptionMenuItem::SubMenu) {
            drawChevronRight(painter, QPointF(textRight - 3.0, pillRect.center().y() + 0.5), chevronColor);
            textRight -= 16;
        }

        QString label;
        QString shortcut;
        splitMenuText(opt->text, &label, &shortcut);

        if (!shortcut.isEmpty()) {
            QFont scFont = opt->font;
            if (scFont.pointSizeF() > 0.0) {
                scFont.setPointSizeF(qMax(8.0, scFont.pointSizeF() - 0.5));
            }
            painter->setFont(scFont);
            painter->setPen(shortcutColor);
            const QFontMetrics scFm(scFont);
            const int scW = scFm.horizontalAdvance(shortcut);
            const QRect scRect(qMax(textLeft, textRight - scW), pillRect.top(),
                               qMin(scW, qMax(0, textRight - textLeft)), pillRect.height());
            painter->drawText(scRect, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, shortcut);
            textRight -= scW + 16;
        }

        painter->setFont(opt->font);
        painter->setPen(textColor);
        const int availW = qMax(8, textRight - textLeft);
        const QString elided = opt->fontMetrics.elidedText(label, Qt::ElideRight, availW);
        painter->drawText(QRect(textLeft, pillRect.top(), availW, pillRect.height()),
                          Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          elided);

        painter->restore();
        return;
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

} // namespace apptheme
