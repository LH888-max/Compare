#include "appleproxystyle.h"

#include "apptheme_tokens.h"
#include "apptheme_internal.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QIconEngine>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QStyleFactory>
#include <QStyleOptionHeader>
#include <QStyleOptionMenuItem>
#include <QStyleOptionProgressBar>
#include <QStyledItemDelegate>
#include <cstring>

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

void drawHeaderChevron(QPainter* painter, const QRectF& rect, bool up, const QColor& color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    const QPointF c = rect.center();
    QPainterPath path;
    if (up) {
        path.moveTo(c.x() - 3.4, c.y() + 1.8);
        path.lineTo(c.x(), c.y() - 1.8);
        path.lineTo(c.x() + 3.4, c.y() + 1.8);
    } else {
        path.moveTo(c.x() - 3.4, c.y() - 1.8);
        path.lineTo(c.x(), c.y() + 1.8);
        path.lineTo(c.x() + 3.4, c.y() - 1.8);
    }
    painter->drawPath(path);
    painter->restore();
}

void paintAlertBadge(QPainter* painter, const QRectF& rect, QStyle::StandardPixmap kind)
{
    if (!painter || rect.isEmpty()) return;
    const Tokens tk = tokens(isDark());
    QColor bg = tk.accentSoft;
    QColor fg = tk.accent;
    QColor ring = tk.accentBorder;
    if (kind == QStyle::SP_MessageBoxWarning) {
        bg = tk.warningBg;
        fg = tk.warning;
        ring = tk.warningBorder;
    } else if (kind == QStyle::SP_MessageBoxCritical) {
        bg = tk.dangerBg;
        fg = tk.danger;
        ring = tk.dangerBorder;
    }

    const qreal side = qMin(rect.width(), rect.height());
    const QPointF center = rect.center();
    const qreal radius = qMax<qreal>(4.0, side * 0.5 - 1.5);
    const qreal scale = side / 44.0;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(ring, qMax<qreal>(1.0, 1.0 * scale)));
    painter->setBrush(bg);
    painter->drawEllipse(center, radius, radius);

    painter->setPen(QPen(fg, qMax<qreal>(1.6, 2.35 * scale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    const qreal cx = center.x();
    const qreal cy = center.y();

    if (kind == QStyle::SP_MessageBoxInformation) {
        painter->drawLine(QPointF(cx, cy - 1.5 * scale), QPointF(cx, cy + 7.5 * scale));
        painter->setPen(Qt::NoPen);
        painter->setBrush(fg);
        painter->drawEllipse(QPointF(cx, cy - 7.0 * scale), 1.65 * scale, 1.65 * scale);
    } else if (kind == QStyle::SP_MessageBoxWarning) {
        painter->drawLine(QPointF(cx, cy - 8.0 * scale), QPointF(cx, cy + 2.2 * scale));
        painter->setPen(Qt::NoPen);
        painter->setBrush(fg);
        painter->drawEllipse(QPointF(cx, cy + 7.2 * scale), 1.65 * scale, 1.65 * scale);
    } else if (kind == QStyle::SP_MessageBoxCritical) {
        const qreal d = 6.2 * scale;
        painter->drawLine(QPointF(cx - d, cy - d), QPointF(cx + d, cy + d));
        painter->drawLine(QPointF(cx + d, cy - d), QPointF(cx - d, cy + d));
    } else if (kind == QStyle::SP_MessageBoxQuestion) {
        QPainterPath qPath;
        qPath.moveTo(cx - 4.4 * scale, cy - 4.8 * scale);
        qPath.cubicTo(cx - 4.4 * scale, cy - 9.2 * scale, cx + 4.8 * scale, cy - 9.2 * scale, cx + 4.8 * scale, cy - 4.2 * scale);
        qPath.cubicTo(cx + 4.8 * scale, cy - 0.8 * scale, cx, cy - 0.8 * scale, cx, cy + 2.4 * scale);
        painter->drawPath(qPath);
        painter->setPen(Qt::NoPen);
        painter->setBrush(fg);
        painter->drawEllipse(QPointF(cx, cy + 7.4 * scale), 1.65 * scale, 1.65 * scale);
    }
    painter->restore();
}

class AlertBadgeIconEngine final : public QIconEngine {
public:
    explicit AlertBadgeIconEngine(QStyle::StandardPixmap kind) : kind_(kind) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode, QIcon::State) override
    {
        paintAlertBadge(painter, QRectF(rect), kind_);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = qApp ? qMax<qreal>(1.0, qApp->devicePixelRatio()) : 1.0;
        const QSize logical = size.isValid() && !size.isEmpty() ? size : QSize(44, 44);
        QPixmap pm(qRound(logical.width() * dpr), qRound(logical.height() * dpr));
        pm.fill(Qt::transparent);
        pm.setDevicePixelRatio(dpr);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(0, 0), logical), mode, state);
        return pm;
    }

    QIconEngine* clone() const override { return new AlertBadgeIconEngine(kind_); }

private:
    QStyle::StandardPixmap kind_;
};

class AppleComboItemDelegate final : public QStyledItemDelegate {
public:
    explicit AppleComboItemDelegate(QComboBox* combo, QObject* parent = nullptr)
        : QStyledItemDelegate(parent), combo_(combo)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QFont font = option.font;
        const QVariant fontVar = index.data(Qt::FontRole);
        if (fontVar.canConvert<QFont>()) {
            font = fontVar.value<QFont>();
        }
        const QFontMetrics fm(font);
        const QString text = index.data(Qt::DisplayRole).toString();
        const QVariant dec = index.data(Qt::DecorationRole);
        const bool hasIcon = dec.canConvert<QIcon>() && !dec.value<QIcon>().isNull();
        const int w = 26 + (hasIcon ? 20 : 0) + fm.horizontalAdvance(text) + 18;
        const int h = qMax(26, fm.height() + 8);
        return QSize(qMax(80, w), h);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (!painter) return;
        const Tokens tk = tokens(isDark());
        const QRect r = option.rect;
        const bool enabled = option.state.testFlag(QStyle::State_Enabled);
        const bool selected = enabled && option.state.testFlag(QStyle::State_Selected);
        const bool hovered = enabled && !selected && option.state.testFlag(QStyle::State_MouseOver);
        const bool isCurrent = combo_ && (index.row() == combo_->currentIndex());

        painter->save();
        painter->fillRect(r, tk.elevated);

        const QRect pillRect = r.adjusted(kPillInsetX, kPillInsetY, -kPillInsetX, -kPillInsetY);
        if (selected || hovered) {
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(selected ? tk.accentFill : tk.hoverSurface);
            painter->drawRoundedRect(pillRect, kPillRadius, kPillRadius);
        }

        if (isCurrent) {
            const QRect checkRect(pillRect.left() + 6, pillRect.center().y() - 7, 14, 14);
            drawCheckMark(painter, checkRect, selected ? QColor(Qt::white) : tk.accent);
        }

        int textLeft = pillRect.left() + 24;
        const QVariant dec = index.data(Qt::DecorationRole);
        if (dec.canConvert<QIcon>()) {
            const QIcon ic = dec.value<QIcon>();
            if (!ic.isNull()) {
                const QRect iconRect(textLeft, pillRect.center().y() - kIconSize / 2, kIconSize, kIconSize);
                const QIcon::Mode mode = !enabled ? QIcon::Disabled
                                                  : (selected ? QIcon::Selected : QIcon::Normal);
                const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
                const QPixmap pm = ic.pixmap(QSize(kIconSize, kIconSize), dpr, mode, QIcon::Off);
                if (!pm.isNull()) {
                    painter->drawPixmap(iconRect, pm);
                }
                textLeft += kIconSize + 6;
            }
        }

        QFont font = option.font;
        const QVariant fontVar = index.data(Qt::FontRole);
        if (fontVar.canConvert<QFont>()) {
            font = fontVar.value<QFont>();
        }
        QColor fg = selected ? QColor(Qt::white)
                             : (enabled ? tk.textPrimary : tk.textDisabled);
        if (!selected && enabled) {
            const QVariant fgVar = index.data(Qt::ForegroundRole);
            if (fgVar.canConvert<QBrush>()) {
                const QColor c = fgVar.value<QBrush>().color();
                if (c.isValid()) fg = c;
            }
        }
        painter->setFont(font);
        painter->setPen(fg);
        const int availW = qMax(8, pillRect.right() - 10 - textLeft);
        const QFontMetrics fm(font);
        const QString text = fm.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, availW);
        painter->drawText(QRect(textLeft, pillRect.top(), availW, pillRect.height()),
                          Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          text);
        painter->restore();
    }

private:
    QPointer<QComboBox> combo_;
};

void installAppleComboDelegate(QComboBox* combo)
{
    if (!combo) return;
    QAbstractItemView* view = combo->view();
    if (!view || view->property("bfcAppleComboDelegate").toBool()) {
        return;
    }
    const QAbstractItemDelegate* cur = view->itemDelegate();
    const char* cls = cur ? cur->metaObject()->className() : "";
    const bool isDefaultQtDelegate = (!cur
        || std::strcmp(cls, "QComboBoxDelegate") == 0
        || std::strcmp(cls, "QStyledItemDelegate") == 0
        || std::strcmp(cls, "QItemDelegate") == 0);
    if (!isDefaultQtDelegate) {
        return;
    }
    view->setProperty("bfcAppleComboDelegate", true);
    view->setMouseTracking(true);
    view->setItemDelegate(new AppleComboItemDelegate(combo, view));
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

void AppleProxyStyle::polish(QWidget* widget)
{
    QProxyStyle::polish(widget);
    if (auto* combo = qobject_cast<QComboBox*>(widget)) {
        if (!combo->property("bfcAppleComboPolished").toBool()) {
            combo->setProperty("bfcAppleComboPolished", true);
            installAppleComboDelegate(combo);
        }
    }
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
    case PM_MessageBoxIconSize:
        return 44;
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

QIcon AppleProxyStyle::standardIcon(StandardPixmap standardIcon,
                                    const QStyleOption* option,
                                    const QWidget* widget) const
{
    switch (standardIcon) {
    case SP_MessageBoxInformation:
    case SP_MessageBoxWarning:
    case SP_MessageBoxCritical:
    case SP_MessageBoxQuestion:
        return QIcon(new AlertBadgeIconEngine(standardIcon));
    default:
        break;
    }
    return QProxyStyle::standardIcon(standardIcon, option, widget);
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
    if (element == PE_IndicatorHeaderArrow) {
        if (const auto* header = qstyleoption_cast<const QStyleOptionHeader*>(option)) {
            if (header->sortIndicator == QStyleOptionHeader::SortUp
                || header->sortIndicator == QStyleOptionHeader::SortDown) {
                const Tokens tk = tokens(isDark());
                const bool enabled = header->state.testFlag(State_Enabled);
                drawHeaderChevron(painter,
                                  QRectF(header->rect),
                                  header->sortIndicator == QStyleOptionHeader::SortUp,
                                  enabled ? tk.textSecondary : tk.textDisabled);
                return;
            }
        }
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
