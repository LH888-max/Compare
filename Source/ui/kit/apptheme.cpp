#include "apptheme.h"
#include "appleproxystyle.h"
#include "apptheme_internal.h"
#include "settingsstore.h"
#include "workflowid.h"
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
    if (lowered == QLatin1String(workflowid::kBinary)
        || lowered == QLatin1String(workflowid::kText)
        || lowered == QLatin1String(workflowid::kFolder)) {
        return lowered;
    }
    return workflowid::id(workflowid::kHome);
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

QColor bookmarkBorderColor(bool dark)
{
    return dark ? QColor(QStringLiteral("#9A3FD0"))
                : QColor(QStringLiteral("#5B3D8F"));
}

QColor editorGutterColor(bool dark)
{
    return dark ? QColor(QStringLiteral("#232326"))
                : QColor(QStringLiteral("#F3F3F6"));
}

QColor manualAlignmentColor(bool dark)
{
    return dark ? QColor(QStringLiteral("#26A69A"))
                : QColor(QStringLiteral("#00897B"));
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

bool isDarkColor(const QColor& color, qreal threshold)
{
    return color.isValid() && color.lightnessF() < threshold;
}

bool isDarkPalette(const QPalette& palette)
{
    return isDarkColor(palette.color(QPalette::Base), 0.5);
}

bool isDarkPalette(const QWidget* widget)
{
    return widget ? isDarkPalette(widget->palette()) : isAppDarkPalette();
}

bool isAppDarkPalette()
{
    return qApp ? isDarkPalette(qApp->palette()) : isDark();
}

SyntaxColors syntaxColors(bool dark)
{
    if (dark) {
        return SyntaxColors{
            QColor(125, 211, 252),
            QColor(94, 234, 212),
            QColor(134, 239, 172),
            QColor(252, 211, 77),
            QColor(148, 163, 184),
            QColor(196, 181, 253)
        };
    }
    return SyntaxColors{
        QColor(29, 78, 216),
        QColor(15, 118, 110),
        QColor(21, 128, 61),
        QColor(180, 83, 9),
        QColor(100, 116, 139),
        QColor(124, 58, 237)
    };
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
                                               workflowid::id(workflowid::kHome)).toString());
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
        tk.hoverSurface = QColor(QStringLiteral("#48484A"));
        tk.pressedSurface = QColor(QStringLiteral("#545458"));
        tk.altRow = QColor(QStringLiteral("#303033"));
        tk.accentText = QColor(QStringLiteral("#64B5FF"));
        tk.dangerBg = QColor(QStringLiteral("#3D2020"));
        tk.dangerHover = QColor(QStringLiteral("#4D2727"));
        tk.dangerPressed = QColor(QStringLiteral("#5C2E2E"));
        tk.dangerBorder = QColor(255, 69, 58, 128);
        tk.warningBg = QColor(QStringLiteral("#3D301D"));
        tk.warningBorder = QColor(255, 159, 10, 128);
        tk.successBg = QColor(QStringLiteral("#1F3826"));
        tk.successBorder = QColor(48, 209, 88, 120);
        tk.controlTrack = QColor(255, 255, 255, 48);
        tk.shadow = QColor(0, 0, 0, 112);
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
        tk.hoverSurface = QColor(QStringLiteral("#ECECF1"));
        tk.pressedSurface = QColor(QStringLiteral("#E2E2E8"));
        tk.altRow = QColor(QStringLiteral("#F9F9FB"));
        tk.accentText = tk.accentFill;
        tk.dangerBg = QColor(QStringLiteral("#FFF5F5"));
        tk.dangerHover = QColor(QStringLiteral("#FFE8E8"));
        tk.dangerPressed = QColor(QStringLiteral("#FFD6D6"));
        tk.dangerBorder = QColor(255, 59, 48, 96);
        tk.warningBg = QColor(QStringLiteral("#FFF8EB"));
        tk.warningBorder = QColor(255, 149, 0, 102);
        tk.successBg = QColor(QStringLiteral("#F0FBF3"));
        tk.successBorder = QColor(52, 199, 89, 96);
        tk.controlTrack = QColor(120, 120, 128, 56);
        tk.shadow = QColor(0, 0, 0, 42);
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

QPair<QColor, QColor> checkerboardColors(bool dark)
{
    const Tokens tk = tokens(dark);
    return dark ? qMakePair(tk.elevated, tk.surface) : qMakePair(tk.surface, tk.sunken);
}

QPair<QColor, QColor> regionHighlightColors(bool dark, bool selected)
{
    const Tokens tk = tokens(dark);
    const QColor base = selected ? tk.warning.lighter(dark ? 125 : 118) : tk.warning;
    QColor fill = base;
    fill.setAlpha(selected ? 48 : 24);
    QColor stroke = base;
    stroke.setAlpha(selected ? 240 : 190);
    return qMakePair(fill, stroke);
}

IconId workflowIcon(const QString& workflowId)
{
    const QString id = workflowId.trimmed().toLower();
    if (id == QLatin1String(workflowid::kFolder)) return IconId::FolderCompare;
    if (id == QLatin1String(workflowid::kText)) return IconId::TextCompare;
    if (id == QLatin1String(workflowid::kTextMerge)) return IconId::TextMerge;
    if (id == QLatin1String(workflowid::kFolderMerge)) return IconId::FolderMerge;
    if (id == QLatin1String(workflowid::kTable)) return IconId::TableCompare;
    if (id == QLatin1String(workflowid::kBinary)) return IconId::Binary;
    if (id == QLatin1String(workflowid::kImage)) return IconId::ImageCompare;
    if (id == QLatin1String(workflowid::kArchive)) return IconId::ArchiveCompare;
    if (id == QLatin1String(workflowid::kExecutable)) return IconId::ExecutableCompare;
    if (id == QLatin1String(workflowid::kMedia)) return IconId::MediaCompare;
    if (id == QLatin1String(workflowid::kRegistry)) return IconId::RegistryCompare;
    return IconId::File;
}

void invalidateCaches()
{
    clearThemeCache();
    diffColorCache().clear();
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
