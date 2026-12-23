#include "apptheme.h"
#include "appleproxystyle.h"
#include "apptheme_internal.h"
#include "settingsstore.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCalendarWidget>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QInputDialog>
#include <QLibrary>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmapCache>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QSettings>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleHints>
#include <QTableView>
#include <QTextCharFormat>
#include <QToolButton>
#include <QWidget>
#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace apptheme {

namespace {

constexpr const char* kThemeModeKey = settingsstore::kThemeMode;
constexpr const char* kAccentModeKey = settingsstore::kAccentMode;
constexpr const char* kClassicMenuKey = settingsstore::kClassicMenu;
constexpr const char* kSmoothScrollKey = "ui/smoothScrolling";
constexpr const char* kStartupPageKey = settingsstore::kStartupPage;
constexpr const char* kMonoFontKey = settingsstore::kMonoFontFamily;
constexpr const char* kMonoSizeKey = settingsstore::kMonoFontSize;

struct ThemeCache {
    bool modeValid = false;
    Mode mode = Mode::System;
    bool accentModeValid = false;
    AccentMode accentMode = AccentMode::Brand;
    bool sysAccentValid = false;
    QColor sysAccent;
    bool tokensValid[2] = {false, false};
    Tokens tkCache[2];
    bool monoMetaValid = false;
    bool smoothValid = false;
    bool smoothEnabled = true;
    QString monoFamily;
    int monoSize = -1;
    QString resolvedMono;
    QHash<int, QFont> monoFonts;
};

ThemeCache& themeCache()
{
    static ThemeCache cache;
    return cache;
}

void clearThemeCache()
{
    ThemeCache& c = themeCache();
    c.modeValid = false;
    c.accentModeValid = false;
    c.sysAccentValid = false;
    c.tokensValid[0] = false;
    c.tokensValid[1] = false;
    c.monoMetaValid = false;
    c.monoFonts.clear();
}

const QSet<QString>& fontFamilySet()
{
    static const QSet<QString> families = []() {
        QSet<QString> set;
        for (const QString& f : QFontDatabase::families()) {
            set.insert(f.toLower());
        }
        return set;
    }();
    return families;
}

QString normalizeStartupPage(const QString& page)
{
    const QString lowered = page.trimmed().toLower();
    if (lowered == QLatin1String("binary")
        || lowered == QLatin1String("text")
        || lowered == QLatin1String("folder")) {
        return lowered;
    }
    return QStringLiteral("home");
}

qreal relativeLuminance(const QColor& c)
{
    auto lin = [](qreal v) -> qreal {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

QColor rawSystemAccentColor()
{
#ifdef Q_OS_WIN
    using DwmColorFn = HRESULT(WINAPI*)(DWORD*, BOOL*);
    static DwmColorFn getDwmColor = []() -> DwmColorFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmColorFn>(dwm.resolve("DwmGetColorizationColor"));
    }();
    if (getDwmColor) {
        DWORD argb = 0;
        BOOL opaque = FALSE;
        if (SUCCEEDED(getDwmColor(&argb, &opaque))) {
            const int r = static_cast<int>((argb >> 16) & 0xffu);
            const int g = static_cast<int>((argb >> 8) & 0xffu);
            const int b = static_cast<int>(argb & 0xffu);
            const QColor dwmColor(r, g, b);
            if (dwmColor.isValid() && dwmColor.saturation() >= 18) {
                return dwmColor;
            }
        }
    }
    const QSettings dwmReg(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM"),
        QSettings::NativeFormat);
    const QVariant accentVar = dwmReg.value(QStringLiteral("AccentColor"));
    if (accentVar.isValid()) {
        const quint32 abgr = accentVar.toUInt();
        const QColor c(static_cast<int>(abgr & 0xffu),
                       static_cast<int>((abgr >> 8) & 0xffu),
                       static_cast<int>((abgr >> 16) & 0xffu));
        if (c.isValid() && c.saturation() >= 18) {
            return c;
        }
    }
#endif
    return QColor(QStringLiteral("#007AFF"));
}

QColor clampAccentContrast(const QColor& base, bool dark, bool forFill)
{
    float h = 0.0f;
    float s = 0.0f;
    float l = 0.0f;
    base.toHsl().getHslF(&h, &s, &l);
    if (h < 0.0f) {
        h = 211.0f / 360.0f;
        s = 1.0f;
    }
    s = std::clamp(s, 0.35f, 0.90f);
    if (forFill) {
        float curL = std::clamp(l, 0.40f, 0.52f);
        QColor c = QColor::fromHslF(h, s, curL);
        while (relativeLuminance(c) > 0.24 && curL > 0.26f) {
            curL -= 0.03f;
            c = QColor::fromHslF(h, s, curL);
        }
        return QColor(c.red(), c.green(), c.blue());
    }
    if (dark) {
        const QColor c = QColor::fromHslF(h, std::clamp(s, 0.55f, 0.95f), std::clamp(l, 0.60f, 0.70f));
        return QColor(c.red(), c.green(), c.blue());
    }
    float curL = std::clamp(l, 0.40f, 0.52f);
    QColor c = QColor::fromHslF(h, s, curL);
    while (relativeLuminance(c) > 0.25 && curL > 0.26f) {
        curL -= 0.03f;
        c = QColor::fromHslF(h, s, curL);
    }
    return QColor(c.red(), c.green(), c.blue());
}

bool& colorSchemeOverriddenFlag()
{
    static bool overridden = false;
    return overridden;
}

bool& colorSchemeSyncGuard()
{
    static bool syncing = false;
    return syncing;
}

bool systemPrefersDark()
{
    if (!colorSchemeOverriddenFlag() && QGuiApplication::instance()) {
        const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) {
            return true;
        }
        if (scheme == Qt::ColorScheme::Light) {
            return false;
        }
    }
#ifdef Q_OS_WIN
    const QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    return personalize.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0;
#else
    return false;
#endif
}

void polishButton(QPushButton* btn)
{
    if (!btn) return;
    if (QStyle* s = btn->style()) {
        s->unpolish(btn);
        s->polish(btn);
    }
    btn->update();
}

void markPrimaryButton(QPushButton* btn)
{
    if (!btn || btn->property("primaryAction").toBool() || btn->property("dangerAction").toBool()) {
        return;
    }
    btn->setProperty("primaryAction", true);
    polishButton(btn);
}

void localizeStandardButtonText(QAbstractButton* btn)
{
    if (!btn) return;
    QString clean = btn->text();
    clean.remove(QLatin1Char('&'));
    clean = clean.trimmed();
    if (clean == QLatin1String("Yes")) btn->setText(QString::fromUtf8("是"));
    else if (clean == QLatin1String("No")) btn->setText(QString::fromUtf8("否"));
    else if (clean == QLatin1String("OK")) btn->setText(QString::fromUtf8("确定"));
    else if (clean == QLatin1String("Cancel")) btn->setText(QString::fromUtf8("取消"));
    else if (clean == QLatin1String("Close")) btn->setText(QString::fromUtf8("关闭"));
    else if (clean == QLatin1String("Apply")) btn->setText(QString::fromUtf8("应用"));
    else if (clean == QLatin1String("Save")) btn->setText(QString::fromUtf8("保存"));
    else if (clean == QLatin1String("Discard")) btn->setText(QString::fromUtf8("放弃"));
    else if (clean == QLatin1String("Retry")) btn->setText(QString::fromUtf8("重试"));
}

void enforceSubmenuGap(QMenu* menu)
{
    if (!menu) return;
    QMenu* parentMenu = qobject_cast<QMenu*>(menu->parentWidget());
    if (!parentMenu || !parentMenu->isVisible()) {
        parentMenu = nullptr;
        QAction* selfAct = menu->menuAction();
        for (QWidget* top : QApplication::topLevelWidgets()) {
            auto* candidate = qobject_cast<QMenu*>(top);
            if (!candidate || candidate == menu || !candidate->isVisible()) continue;
            if (selfAct && candidate->actions().contains(selfAct)) {
                parentMenu = candidate;
                break;
            }
        }
    }
    if (!parentMenu || !parentMenu->isVisible()) return;
    constexpr int kDesiredGap = 6;
    const QRect pr = parentMenu->frameGeometry();
    const QRect mr = menu->frameGeometry();
    if (mr.center().x() >= pr.center().x()) {
        const int targetX = pr.right() + kDesiredGap;
        if (mr.left() < targetX) {
            QScreen* scr = menu->screen() ? menu->screen() : QGuiApplication::primaryScreen();
            const QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
            if (targetX + mr.width() <= avail.right()) {
                menu->move(targetX, menu->y());
            } else {
                menu->move(qMax(avail.left(), pr.left() - mr.width() - kDesiredGap), menu->y());
            }
        }
    } else {
        const int targetRight = pr.left() - kDesiredGap;
        if (mr.right() > targetRight) {
            menu->move(targetRight - mr.width(), menu->y());
        }
    }
}

void localizeStandardMenuActions(QMenu* menu)
{
    if (!menu) return;
    static const QPair<QLatin1String, const char*> kMap[] = {
        {QLatin1String("Undo"), "撤销"},
        {QLatin1String("Redo"), "重做"},
        {QLatin1String("Cut"), "剪切"},
        {QLatin1String("Copy"), "复制"},
        {QLatin1String("Paste"), "粘贴"},
        {QLatin1String("Delete"), "删除"},
        {QLatin1String("Select All"), "全选"},
        {QLatin1String("Copy Link Location"), "复制链接"}
    };
    for (QAction* act : menu->actions()) {
        if (!act || act->isSeparator()) continue;
        const QString raw = act->text();
        const qsizetype tab = raw.indexOf(QLatin1Char('\t'));
        QString label = (tab >= 0 ? raw.left(tab) : raw);
        const QString suffix = (tab >= 0 ? raw.mid(tab) : QString());
        label.remove(QLatin1Char('&'));
        label = label.trimmed();
        for (const auto& entry : kMap) {
            if (label == entry.first) {
                act->setText(QString::fromUtf8(entry.second) + suffix);
                break;
            }
        }
    }
}

class AppleCalendarDayDelegate final : public QStyledItemDelegate {
public:
    explicit AppleCalendarDayDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (index.row() >= 1 && option.state.testFlag(QStyle::State_Selected)) {
            const Tokens tk = tokens(isDark());
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->fillRect(option.rect, tk.elevated);
            const QRect pill = option.rect.adjusted(3, 2, -3, -2);
            painter->setPen(Qt::NoPen);
            painter->setBrush(tk.accentFill);
            painter->drawRoundedRect(pill, 6.0, 6.0);
            painter->setFont(option.font);
            painter->setPen(QColor(Qt::white));
            painter->drawText(pill, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
            painter->restore();
            return;
        }
        QStyledItemDelegate::paint(painter, option, index);
    }
};

void styleCalendarPopups(QWidget* popup, bool dark)
{
    if (!popup) return;
    const QList<QCalendarWidget*> calendars = popup->findChildren<QCalendarWidget*>();
    if (calendars.isEmpty()) return;
    const Tokens tk = tokens(dark);
    QTextCharFormat weekendFmt;
    weekendFmt.setForeground(dark ? QColor(QStringLiteral("#FF6961"))
                                  : QColor(QStringLiteral("#D70015")));
    QTextCharFormat headerFmt;
    headerFmt.setForeground(tk.textSecondary);
    headerFmt.setBackground(tk.sidebar);
    for (QCalendarWidget* cal : calendars) {
        cal->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
        cal->setWeekdayTextFormat(Qt::Saturday, weekendFmt);
        cal->setWeekdayTextFormat(Qt::Sunday, weekendFmt);
        cal->setHeaderTextFormat(headerFmt);
        if (auto* prevBtn = cal->findChild<QToolButton*>(QStringLiteral("qt_calendar_prevmonth"))) {
            prevBtn->setIcon(iconForName(QStringLiteral("chevronleft"), tk.textPrimary));
            prevBtn->setIconSize(QSize(14, 14));
        }
        if (auto* nextBtn = cal->findChild<QToolButton*>(QStringLiteral("qt_calendar_nextmonth"))) {
            nextBtn->setIcon(iconForName(QStringLiteral("chevronright"), tk.textPrimary));
            nextBtn->setIconSize(QSize(14, 14));
        }
        if (auto* view = cal->findChild<QTableView*>(QStringLiteral("qt_calendar_calendarview"))) {
            if (!view->property("bfcAppleCalDelegate").toBool()) {
                view->setProperty("bfcAppleCalDelegate", true);
                view->setItemDelegate(new AppleCalendarDayDelegate(view));
            }
        }
    }
}

class DialogFrameEventFilter final : public QObject {
public:
    explicit DialogFrameEventFilter(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!event || (event->type() != QEvent::Show && event->type() != QEvent::WinIdChange)) {
            return false;
        }
        auto* widget = qobject_cast<QWidget*>(watched);
        if (!widget || !widget->isWindow()) {
            return false;
        }
        const Qt::WindowFlags flags = widget->windowFlags();
        auto* menu = qobject_cast<QMenu*>(widget);
        const bool isPopup = ((flags & Qt::Popup) == Qt::Popup) || menu != nullptr;
        if (isPopup) {
            if (!widget->testAttribute(Qt::WA_TranslucentBackground)
                && widget->objectName() != QLatin1String("cmdPalette")) {
                detail::applyPopupFrame(widget, isDark());
            }
            if (event->type() == QEvent::Show) {
                if (menu) {
                    localizeStandardMenuActions(menu);
                    enforceSubmenuGap(menu);
                } else {
                    styleCalendarPopups(widget, isDark());
                }
            }
            return false;
        }
        auto* dialog = qobject_cast<QDialog*>(widget);
        if (!dialog || (flags & Qt::FramelessWindowHint)) {
            return false;
        }
        applyWindowFrame(dialog, isDark());
        if (event->type() == QEvent::Show) {
            if (auto* msgBox = qobject_cast<QMessageBox*>(dialog)) {
                const QList<QAbstractButton*> btns = msgBox->buttons();
                for (QAbstractButton* b : btns) {
                    localizeStandardButtonText(b);
                }
                QPushButton* primary = msgBox->defaultButton();
                if (!primary) {
                    for (QAbstractButton* b : btns) {
                        const QMessageBox::ButtonRole role = msgBox->buttonRole(b);
                        if (role == QMessageBox::AcceptRole || role == QMessageBox::YesRole) {
                            primary = qobject_cast<QPushButton*>(b);
                            break;
                        }
                    }
                    if (!primary && btns.size() == 1) {
                        primary = qobject_cast<QPushButton*>(btns.first());
                    }
                }
                markPrimaryButton(primary);
            } else if (qobject_cast<QInputDialog*>(dialog)) {
                if (auto* box = dialog->findChild<QDialogButtonBox*>()) {
                    for (QAbstractButton* b : box->buttons()) {
                        localizeStandardButtonText(b);
                    }
                    markPrimaryButton(box->button(QDialogButtonBox::Ok));
                }
            }
            for (QPushButton* pb : dialog->findChildren<QPushButton*>()) {
                if (pb->property("primaryAction").toBool() || pb->property("dangerAction").toBool()) {
                    polishButton(pb);
                }
            }
        }
        return false;
    }
};

} // namespace

namespace detail {

QColor blendColors(const QColor& base, const QColor& overlay, qreal ratio)
{
    const qreal t = std::clamp(ratio, 0.0, 1.0);
    return QColor(
        qRound((base.redF() * (1.0 - t) + overlay.redF() * t) * 255.0),
        qRound((base.greenF() * (1.0 - t) + overlay.greenF() * t) * 255.0),
        qRound((base.blueF() * (1.0 - t) + overlay.blueF() * t) * 255.0));
}

} // namespace detail

QColor blendOver(const QColor& fg, const QColor& bg)
{
    const qreal a = std::clamp(static_cast<qreal>(fg.alphaF()), 0.0, 1.0);
    const qreal inv = 1.0 - a;
    return QColor(
        qRound((fg.redF() * a + bg.redF() * inv) * 255.0),
        qRound((fg.greenF() * a + bg.greenF() * inv) * 255.0),
        qRound((fg.blueF() * a + bg.blueF() * inv) * 255.0));
}

QString toCssRgba(const QColor& color)
{
    if (!color.isValid()) {
        return QStringLiteral("transparent");
    }
    if (color.alpha() >= 255) {
        return color.name(QColor::HexRgb);
    }
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(QString::number(color.alphaF(), 'f', 3));
}

QBrush missingHatchBrush(bool dark)
{
    return QBrush(dark ? QColor(QStringLiteral("#3A3A3C"))
                       : QColor(QStringLiteral("#E5E5EA")),
                  Qt::BDiagPattern);
}

QColor bookmarkColor(bool dark)
{
    return dark ? QColor(QStringLiteral("#BF5AF2"))
                : QColor(QStringLiteral("#7D5BD6"));
}

QString modeKey(Mode mode)
{
    switch (mode) {
    case Mode::Light:
        return QStringLiteral("light");
    case Mode::Dark:
        return QStringLiteral("dark");
    case Mode::System:
    default:
        return QStringLiteral("system");
    }
}

Mode parseMode(const QString& key)
{
    const QString lowered = key.trimmed().toLower();
    if (lowered == QLatin1String("light")) {
        return Mode::Light;
    }
    if (lowered == QLatin1String("dark")) {
        return Mode::Dark;
    }
    return Mode::System;
}

Mode currentMode()
{
    ThemeCache& c = themeCache();
    if (!c.modeValid) {
        const QSettings settings = settingsstore::open();
        c.mode = parseMode(settings.value(QString::fromLatin1(kThemeModeKey),
                                          QStringLiteral("system")).toString());
        c.modeValid = true;
    }
    return c.mode;
}

void syncColorScheme(Mode mode)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (!QGuiApplication::instance() || colorSchemeSyncGuard()) {
        return;
    }
    QStyleHints* hints = QGuiApplication::styleHints();
    if (!hints) {
        return;
    }
    struct Guard {
        bool& active;
        explicit Guard(bool& flag) : active(flag) { active = true; }
        ~Guard() { active = false; }
    } guard(colorSchemeSyncGuard());

    if (mode == Mode::System) {
        colorSchemeOverriddenFlag() = false;
        hints->unsetColorScheme();
    } else if (mode == Mode::Dark) {
        colorSchemeOverriddenFlag() = true;
        hints->setColorScheme(Qt::ColorScheme::Dark);
    } else {
        colorSchemeOverriddenFlag() = true;
        hints->setColorScheme(Qt::ColorScheme::Light);
    }
#else
    Q_UNUSED(mode);
#endif
}

void setMode(Mode mode)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kThemeModeKey), modeKey(mode));
    settings.remove(QStringLiteral("appearance/darkTheme"));
    settings.sync();
    clearThemeCache();
    QPixmapCache::clear();
    syncColorScheme(mode);
}

bool isDark(Mode mode)
{
    if (mode == Mode::Dark) {
        return true;
    }
    if (mode == Mode::Light) {
        return false;
    }
    return systemPrefersDark();
}

bool isDark()
{
    return isDark(currentMode());
}

QString accentModeKey(AccentMode mode)
{
    return mode == AccentMode::System ? QStringLiteral("system") : QStringLiteral("brand");
}

AccentMode parseAccentMode(const QString& key)
{
    return key.trimmed().toLower() == QLatin1String("system")
        ? AccentMode::System
        : AccentMode::Brand;
}

AccentMode currentAccentMode()
{
    ThemeCache& c = themeCache();
    if (!c.accentModeValid) {
        const QSettings settings = settingsstore::open();
        c.accentMode = parseAccentMode(settings.value(QString::fromLatin1(kAccentModeKey),
                                                      QStringLiteral("brand")).toString());
        c.accentModeValid = true;
    }
    return c.accentMode;
}

void setAccentMode(AccentMode mode)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kAccentModeKey), accentModeKey(mode));
    settings.sync();
    clearThemeCache();
    QPixmapCache::clear();
}

bool classicMenu()
{
    const QSettings settings = settingsstore::open();
    return settings.value(QString::fromLatin1(kClassicMenuKey), false).toBool();
}

void setClassicMenu(bool enabled)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kClassicMenuKey), enabled);
    settings.sync();
}

QString startupPage()
{
    const QSettings settings = settingsstore::open();
    return normalizeStartupPage(settings.value(QString::fromLatin1(kStartupPageKey),
                                               QStringLiteral("home")).toString());
}

void setStartupPage(const QString& page)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kStartupPageKey), normalizeStartupPage(page));
    settings.sync();
}

bool smoothScrolling()
{
    ThemeCache& c = themeCache();
    if (!c.smoothValid) {
        const QSettings settings = settingsstore::open();
        c.smoothEnabled = settings.value(QString::fromLatin1(kSmoothScrollKey), true).toBool();
        c.smoothValid = true;
    }
    return c.smoothEnabled;
}

void setSmoothScrolling(bool enabled)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kSmoothScrollKey), enabled);
    settings.sync();
    ThemeCache& c = themeCache();
    c.smoothEnabled = enabled;
    c.smoothValid = true;
}

QString monoFontFamily()
{
    const QSettings settings = settingsstore::open();
    return settings.value(QString::fromLatin1(kMonoFontKey)).toString().trimmed();
}

void setMonoFontFamily(const QString& family)
{
    QSettings settings = settingsstore::open();
    if (family.trimmed().isEmpty()) {
        settings.remove(QString::fromLatin1(kMonoFontKey));
    } else {
        settings.setValue(QString::fromLatin1(kMonoFontKey), family.trimmed());
    }
    settings.sync();
    clearThemeCache();
}

int monoFontSize()
{
    const QSettings settings = settingsstore::open();
    const int val = settings.value(QString::fromLatin1(kMonoSizeKey), 10).toInt();
    return qBound(8, val, 24);
}

void setMonoFontSize(int pointSize)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kMonoSizeKey), qBound(8, pointSize, 24));
    settings.sync();
    clearThemeCache();
}

Tokens tokens(bool dark)
{
    ThemeCache& c = themeCache();
    const int slot = dark ? 1 : 0;
    if (c.tokensValid[slot]) {
        return c.tkCache[slot];
    }

    Tokens tk;
    const bool useSystemAccent = (currentAccentMode() == AccentMode::System);
    QColor sysAccent;
    if (useSystemAccent) {
        if (!c.sysAccentValid) {
            c.sysAccent = rawSystemAccentColor();
            c.sysAccentValid = true;
        }
        sysAccent = c.sysAccent;
    }

    if (dark) {
        tk.canvas = QColor(QStringLiteral("#1C1C1E"));
        tk.sidebar = QColor(QStringLiteral("#222225"));
        tk.surface = QColor(QStringLiteral("#2C2C2E"));
        tk.elevated = QColor(QStringLiteral("#3A3A3C"));
        tk.sunken = QColor(QStringLiteral("#141416"));
        tk.segmentedTrack = QColor(255, 255, 255, 20);  // rgba(255,255,255,0.08)
        tk.border = QColor(255, 255, 255, 23);          // rgba(255,255,255,0.09)
        tk.borderStrong = QColor(255, 255, 255, 41);    // rgba(255,255,255,0.16)
        tk.borderOpaque = blendOver(tk.border, tk.canvas);
        tk.edgeLight = QColor(255, 255, 255, 36);       // rgba(255,255,255,0.14)
        tk.edgeShadow = QColor(0, 0, 0, 96);            // rgba(0,0,0,0.38)
        tk.textPrimary = QColor(QStringLiteral("#F5F5F7"));
        tk.textSecondary = QColor(QStringLiteral("#98989D"));
        tk.textMuted = QColor(QStringLiteral("#98989D"));
        tk.textDisabled = QColor(QStringLiteral("#636366"));
        tk.accent = useSystemAccent
            ? clampAccentContrast(sysAccent, true, false)
            : QColor(QStringLiteral("#0A84FF"));
        tk.accentFill = useSystemAccent
            ? clampAccentContrast(sysAccent, false, true)
            : QColor(QStringLiteral("#0070E0"));
        tk.accentHover = useSystemAccent
            ? detail::blendColors(tk.accentFill, Qt::white, 0.14)
            : QColor(QStringLiteral("#1A84FF"));
        tk.accentPressed = detail::blendColors(tk.accentFill, Qt::black, 0.18);
        tk.accentSoft = detail::blendColors(tk.surface, tk.accent, 0.20);
        tk.accentBorder = detail::blendColors(blendOver(tk.borderStrong, tk.surface), tk.accent, 0.45);
        tk.danger = QColor(QStringLiteral("#FF453A"));
        tk.dangerText = QColor(QStringLiteral("#FF6961"));
        tk.warning = QColor(QStringLiteral("#FF9F0A"));
        tk.success = QColor(QStringLiteral("#30D158"));
    } else {
        tk.canvas = QColor(QStringLiteral("#F5F5F7"));
        tk.sidebar = QColor(QStringLiteral("#F1F1F4"));
        tk.surface = QColor(QStringLiteral("#FFFFFF"));
        tk.elevated = QColor(QStringLiteral("#FFFFFF"));
        tk.sunken = QColor(QStringLiteral("#EBEBF0"));
        tk.segmentedTrack = QColor(0, 0, 0, 15);        // rgba(0,0,0,0.06)
        tk.border = QColor(0, 0, 0, 20);                // rgba(0,0,0,0.08)
        tk.borderStrong = QColor(0, 0, 0, 38);          // rgba(0,0,0,0.15)
        tk.borderOpaque = blendOver(tk.border, tk.canvas);
        tk.edgeLight = QColor(255, 255, 255, 204);      // rgba(255,255,255,0.80)
        tk.edgeShadow = QColor(0, 0, 0, 41);            // rgba(0,0,0,0.16)
        tk.textPrimary = QColor(QStringLiteral("#1D1D1F"));
        tk.textSecondary = QColor(QStringLiteral("#6E6E73"));
        tk.textMuted = QColor(QStringLiteral("#6E6E73"));
        tk.textDisabled = QColor(QStringLiteral("#AEAEB2"));
        tk.accent = useSystemAccent
            ? clampAccentContrast(sysAccent, false, false)
            : QColor(QStringLiteral("#007AFF"));
        tk.accentFill = useSystemAccent
            ? clampAccentContrast(sysAccent, false, true)
            : QColor(QStringLiteral("#0066D6"));
        tk.accentHover = useSystemAccent
            ? detail::blendColors(tk.accentFill, Qt::black, 0.14)
            : QColor(QStringLiteral("#0055B3"));
        tk.accentPressed = detail::blendColors(tk.accentFill, Qt::black, 0.24);
        tk.accentSoft = detail::blendColors(tk.surface, tk.accent, 0.11);
        tk.accentBorder = detail::blendColors(blendOver(tk.borderStrong, tk.surface), tk.accent, 0.45);
        tk.danger = QColor(QStringLiteral("#FF3B30"));
        tk.dangerText = QColor(QStringLiteral("#D70015"));
        tk.warning = QColor(QStringLiteral("#FF9500"));
        tk.success = QColor(QStringLiteral("#34C759"));
    }
    c.tkCache[slot] = tk;
    c.tokensValid[slot] = true;
    return tk;
}

QVariantMap themeTokensMap(bool dark)
{
    const Tokens tk = tokens(dark);
    const QColor hoverSurface = dark ? QColor(QStringLiteral("#48484A"))
                                     : QColor(QStringLiteral("#ECECF1"));
    const QColor pressedSurface = dark ? QColor(QStringLiteral("#545458"))
                                       : QColor(QStringLiteral("#E2E2E8"));
    const QColor cardHoverSurface = detail::blendColors(tk.surface, tk.textPrimary, dark ? 0.05 : 0.025);
    const QColor cardShadow = dark ? QColor(0, 0, 0, 96) : QColor(0, 0, 0, 18);
    const QColor dangerSoft = detail::blendColors(tk.surface, tk.danger, dark ? 0.18 : 0.09);
    const QColor dangerBorder = detail::blendColors(blendOver(tk.borderStrong, tk.surface), tk.danger, dark ? 0.50 : 0.40);
    auto toQmlColor = [](const QColor& color) -> QString {
        if (!color.isValid()) {
            return QStringLiteral("transparent");
        }
        return color.alpha() >= 255 ? color.name(QColor::HexRgb) : color.name(QColor::HexArgb);
    };
    return {
        {QStringLiteral("isDark"), dark},
        {QStringLiteral("canvas"), toQmlColor(tk.canvas)},
        {QStringLiteral("sidebar"), toQmlColor(tk.sidebar)},
        {QStringLiteral("surface"), toQmlColor(tk.surface)},
        {QStringLiteral("elevated"), toQmlColor(tk.elevated)},
        {QStringLiteral("sunken"), toQmlColor(tk.sunken)},
        {QStringLiteral("segmentedTrack"), toQmlColor(tk.segmentedTrack)},
        {QStringLiteral("hover"), toQmlColor(hoverSurface)},
        {QStringLiteral("cardHover"), toQmlColor(cardHoverSurface)},
        {QStringLiteral("cardShadow"), toQmlColor(cardShadow)},
        {QStringLiteral("pressed"), toQmlColor(pressedSurface)},
        {QStringLiteral("border"), toQmlColor(tk.border)},
        {QStringLiteral("borderStrong"), toQmlColor(tk.borderStrong)},
        {QStringLiteral("borderOpaque"), toQmlColor(tk.borderOpaque)},
        {QStringLiteral("edgeLight"), toQmlColor(tk.edgeLight)},
        {QStringLiteral("edgeShadow"), toQmlColor(tk.edgeShadow)},
        {QStringLiteral("textPrimary"), toQmlColor(tk.textPrimary)},
        {QStringLiteral("textSecondary"), toQmlColor(tk.textSecondary)},
        {QStringLiteral("textMuted"), toQmlColor(tk.textMuted)},
        {QStringLiteral("textDisabled"), toQmlColor(tk.textDisabled)},
        {QStringLiteral("accent"), toQmlColor(tk.accent)},
        {QStringLiteral("accentFill"), toQmlColor(tk.accentFill)},
        {QStringLiteral("accentHover"), toQmlColor(tk.accentHover)},
        {QStringLiteral("accentPressed"), toQmlColor(tk.accentPressed)},
        {QStringLiteral("accentSoft"), toQmlColor(tk.accentSoft)},
        {QStringLiteral("accentBorder"), toQmlColor(tk.accentBorder)},
        {QStringLiteral("accentForeground"), QStringLiteral("#ffffff")},
        {QStringLiteral("danger"), toQmlColor(tk.danger)},
        {QStringLiteral("dangerText"), toQmlColor(tk.dangerText)},
        {QStringLiteral("dangerSoft"), toQmlColor(dangerSoft)},
        {QStringLiteral("dangerBorder"), toQmlColor(dangerBorder)},
        {QStringLiteral("warning"), toQmlColor(tk.warning)},
        {QStringLiteral("success"), toQmlColor(tk.success)}
    };
}

QColor accentColor(bool dark)
{
    return tokens(dark).accent;
}

QColor accentSoftColor(bool dark)
{
    return tokens(dark).accentSoft;
}

QFont monoFont(int pointSize)
{
    ThemeCache& c = themeCache();
    if (!c.monoMetaValid) {
        const QSettings settings = settingsstore::open();
        c.monoFamily = settings.value(QString::fromLatin1(kMonoFontKey)).toString().trimmed();
        c.monoSize = settings.value(QString::fromLatin1(kMonoSizeKey), -1).toInt();

        const QFont systemFixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        QString chosenFamily = systemFixed.family();
        const QSet<QString>& families = fontFamilySet();
        const QStringList preferred = {
            c.monoFamily,
            QStringLiteral("Cascadia Mono"),
            QStringLiteral("JetBrains Mono"),
            QStringLiteral("Consolas")
        };
        for (const QString& candidate : preferred) {
            if (!candidate.isEmpty() && families.contains(candidate.toLower())) {
                chosenFamily = candidate;
                break;
            }
        }
        c.resolvedMono = chosenFamily;
        c.monoMetaValid = true;
    }

    int targetSize = pointSize > 0 ? pointSize : c.monoSize;
    if (targetSize <= 0) {
        const QFont systemFixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        targetSize = systemFixed.pointSize() > 0 ? systemFixed.pointSize() : 10;
    }
    auto it = c.monoFonts.constFind(targetSize);
    if (it != c.monoFonts.constEnd()) {
        return it.value();
    }

    QFont font(c.resolvedMono, targetSize);
    font.setFamilies(QStringList{
        c.resolvedMono,
        QStringLiteral("Cascadia Mono"),
        QStringLiteral("JetBrains Mono"),
        QStringLiteral("Consolas"),
        QStringLiteral("Microsoft YaHei UI")
    });
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    c.monoFonts.insert(targetSize, font);
    return font;
}

QPalette buildPalette(bool dark)
{
    const Tokens tk = tokens(dark);
    QPalette palette;
    palette.setColor(QPalette::Window, tk.canvas);
    palette.setColor(QPalette::WindowText, tk.textPrimary);
    palette.setColor(QPalette::Base, tk.surface);
    palette.setColor(QPalette::AlternateBase, dark ? QColor(QStringLiteral("#323236"))
                                                   : QColor(QStringLiteral("#F9F9FB")));
    palette.setColor(QPalette::ToolTipBase, tk.elevated);
    palette.setColor(QPalette::ToolTipText, tk.textPrimary);
    palette.setColor(QPalette::Text, tk.textPrimary);
    palette.setColor(QPalette::PlaceholderText, tk.textDisabled);
    palette.setColor(QPalette::Button, dark ? tk.elevated : tk.surface);
    palette.setColor(QPalette::ButtonText, tk.textPrimary);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, tk.accent);
    const QColor selectBg = detail::blendColors(tk.surface, tk.accent, dark ? 0.34 : 0.22);
    palette.setColor(QPalette::Highlight, selectBg);
    palette.setColor(QPalette::HighlightedText, tk.textPrimary);
    palette.setColor(QPalette::Mid, tk.borderOpaque);
    palette.setColor(QPalette::Dark, tk.sunken);
    palette.setColor(QPalette::Light, tk.surface);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, tk.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, tk.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, tk.textDisabled);
    return palette;
}

static QString diffRoleKey(DiffColorRole role)
{
    switch (role) {
    case DiffColorRole::Equal: return QStringLiteral("equal");
    case DiffColorRole::Different: return QStringLiteral("different");
    case DiffColorRole::LeftOnly: return QStringLiteral("leftOnly");
    case DiffColorRole::RightOnly: return QStringLiteral("rightOnly");
    case DiffColorRole::Conflict: return QStringLiteral("conflict");
    case DiffColorRole::MinorDiff: return QStringLiteral("minorDiff");
    case DiffColorRole::Moved: return QStringLiteral("moved");
    }
    return QStringLiteral("different");
}

QColor defaultDiffColor(DiffColorRole role, bool dark)
{
    switch (role) {
    case DiffColorRole::Equal:     return dark ? QColor(34, 52, 40) : QColor(238, 248, 241);
    case DiffColorRole::Different: return dark ? QColor(72, 40, 44) : QColor(255, 239, 241);
    case DiffColorRole::LeftOnly:  return dark ? QColor(66, 53, 34) : QColor(255, 246, 232);
    case DiffColorRole::RightOnly: return dark ? QColor(33, 54, 76) : QColor(236, 245, 255);
    case DiffColorRole::Conflict:  return dark ? QColor(78, 40, 62) : QColor(255, 232, 244);
    case DiffColorRole::MinorDiff: return dark ? QColor(52, 52, 56) : QColor(244, 244, 248);
    case DiffColorRole::Moved:     return dark ? QColor(56, 44, 78) : QColor(242, 236, 255);
    }
    return dark ? QColor(72, 40, 44) : QColor(255, 239, 241);
}

static QHash<int, QColor>& diffColorCache()
{
    static QHash<int, QColor> cache;
    return cache;
}

QColor diffColor(DiffColorRole role, bool dark)
{
    const int cacheKey = (static_cast<int>(role) << 1) | (dark ? 1 : 0);
    auto& cache = diffColorCache();
    const auto it = cache.constFind(cacheKey);
    if (it != cache.constEnd()) {
        return it.value();
    }
    QSettings s = settingsstore::open();
    const QString key = QStringLiteral("diffPalette/%1/%2")
                            .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                 diffRoleKey(role));
    const QString hex = s.value(key).toString().trimmed();
    const QColor c(hex);
    const QColor resolved = c.isValid() ? c : defaultDiffColor(role, dark);
    cache.insert(cacheKey, resolved);
    return resolved;
}

void setDiffColor(DiffColorRole role, const QColor& color, bool dark)
{
    if (!color.isValid()) return;
    QSettings s = settingsstore::open();
    const QString key = QStringLiteral("diffPalette/%1/%2")
                            .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                 diffRoleKey(role));
    s.setValue(key, color.name(QColor::HexRgb));
    s.sync();
    diffColorCache().clear();
}

void resetDiffColors()
{
    QSettings s = settingsstore::open();
    s.remove(QStringLiteral("diffPalette"));
    s.sync();
    diffColorCache().clear();
}

QVector<ShortcutEntry> shortcutDefinitions()
{
    return {
        {QStringLiteral("cmdPalette"), QString::fromUtf8("打开全局命令面板"), QStringLiteral("Ctrl+K")},
        {QStringLiteral("newWindow"), QString::fromUtf8("新建独立窗口"), QStringLiteral("Ctrl+N")},
        {QStringLiteral("recompare"), QString::fromUtf8("开始 / 重新比较"), QStringLiteral("F5")},
        {QStringLiteral("cancelTask"), QString::fromUtf8("取消当前比较任务"), QStringLiteral("Esc")},
        {QStringLiteral("nextDiff"), QString::fromUtf8("跳转到下一处差异"), QStringLiteral("F8")},
        {QStringLiteral("prevDiff"), QString::fromUtf8("跳转到上一处差异"), QStringLiteral("F7")},
        {QStringLiteral("find"), QString::fromUtf8("查找内容"), QStringLiteral("Ctrl+F")},
        {QStringLiteral("replace"), QString::fromUtf8("查找与替换"), QStringLiteral("Ctrl+H")},
        {QStringLiteral("goToLine"), QString::fromUtf8("跳转到行 / 偏移"), QStringLiteral("Ctrl+G")},
        {QStringLiteral("printPreview"), QString::fromUtf8("打印预览 / 导出 PDF"), QStringLiteral("Ctrl+P")},
        {QStringLiteral("folderCompare"), QString::fromUtf8("新建文件夹比较"), QStringLiteral("Ctrl+Shift+D")},
        {QStringLiteral("textCompare"), QString::fromUtf8("新建文本比较"), QStringLiteral("Ctrl+Shift+T")},
        {QStringLiteral("clipboardCompare"), QString::fromUtf8("新建剪贴板比较"), QStringLiteral("Ctrl+Shift+C")}
    };
}

QString customShortcut(const QString& id)
{
    QSettings s = settingsstore::open();
    const QString val = s.value(QStringLiteral("shortcuts/") + id).toString().trimmed();
    if (!val.isEmpty()) return val;
    for (const auto& def : shortcutDefinitions()) {
        if (def.id == id) return def.defaultSequence;
    }
    return QString();
}

void setCustomShortcut(const QString& id, const QString& sequence)
{
    QSettings s = settingsstore::open();
    s.setValue(QStringLiteral("shortcuts/") + id, sequence.trimmed());
    s.sync();
}

void resetCustomShortcuts()
{
    QSettings s = settingsstore::open();
    s.remove(QStringLiteral("shortcuts"));
    s.sync();
}

void invalidateCaches()
{
    clearThemeCache();
    diffColorCache().clear();
}

void installDialogFrameHook(QApplication& app)
{
    if (app.property("bfcDialogFrameHookInstalled").toBool()) {
        return;
    }
    app.setProperty("bfcDialogFrameHookInstalled", true);
    app.installEventFilter(new DialogFrameEventFilter(&app));
}

void refreshTopLevelFrames(bool dark)
{
    const QWidgetList tops = QApplication::topLevelWidgets();
    for (QWidget* w : tops) {
        if (!w || !w->isWindow()) {
            continue;
        }
        const Qt::WindowFlags flags = w->windowFlags();
        if (((flags & Qt::Popup) == Qt::Popup) || qobject_cast<QMenu*>(w)) {
            if (w->isVisible() && !w->testAttribute(Qt::WA_TranslucentBackground)
                && w->objectName() != QLatin1String("cmdPalette")) {
                detail::applyPopupFrame(w, dark);
            }
            continue;
        }
        if (auto* dlg = qobject_cast<QDialog*>(w)) {
            if (!(flags & Qt::FramelessWindowHint)) {
                applyWindowFrame(dlg, dark);
            }
        }
    }
}

void applyApplicationStyle(QApplication& app)
{
    if (!app.property("bfcFusionStyleApplied").toBool()) {
        app.setStyle(new AppleProxyStyle());
        app.setProperty("bfcFusionStyleApplied", true);
        app.setProperty("bfcBaseStyleName", QStringLiteral("fusion"));
    }
    workflowux::configureApplicationFont(app);
    if (QStyleHints* hints = QGuiApplication::styleHints()) {
        hints->setShowShortcutsInContextMenus(true);
    }
    const Mode mode = currentMode();
    syncColorScheme(mode);
    const bool dark = isDark(mode);
    app.setPalette(buildPalette(dark));
    app.setStyleSheet(buildStyleSheet(dark));
    installDialogFrameHook(app);
    refreshTopLevelFrames(dark);
}

} // namespace apptheme
