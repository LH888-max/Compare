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
    std::uint64_t settingsGen = 0;
    quint64 styleVersion = 1;
    bool modeValid = false;
    Mode mode = Mode::System;
    bool accentModeValid = false;
    AccentMode accentMode = AccentMode::Brand;
    bool sysAccentValid = false;
    QColor sysAccent;
    bool sysDarkValid = false;
    bool sysDark = false;
    bool tokensValid[2] = {false, false};
    Tokens tkCache[2];
    bool monoMetaValid = false;
    bool smoothValid = false;
    bool smoothEnabled = true;
    bool classicMenuValid = false;
    bool classicMenuEnabled = false;
    bool startupPageValid = false;
    QString startupPageValue;
    bool singleInstanceValid = false;
    bool singleInstanceEnabled = true;
    bool monoFamilyValid = false;
    QString monoFamily;
    bool monoSizeValid = false;
    int monoSize = -1;
    QString resolvedMono;
    QHash<int, QFont> monoFonts;
};

ThemeCache& themeCache();
void clearThemeCache();

ThemeCache& themeCache()
{
    static ThemeCache cache;
    const std::uint64_t gen = settingsstore::cacheGeneration();
    if (cache.settingsGen != gen) {
        cache.settingsGen = gen;
        cache.modeValid = false;
        cache.accentModeValid = false;
        cache.sysAccentValid = false;
        cache.tokensValid[0] = false;
        cache.tokensValid[1] = false;
        cache.monoMetaValid = false;
        cache.smoothValid = false;
        cache.classicMenuValid = false;
        cache.startupPageValid = false;
        cache.singleInstanceValid = false;
        cache.monoFamilyValid = false;
        cache.monoSizeValid = false;
        cache.monoFonts.clear();
        ++cache.styleVersion;
    }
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
    c.classicMenuValid = false;
    c.startupPageValid = false;
    c.singleInstanceValid = false;
    c.monoFamilyValid = false;
    c.monoSizeValid = false;
    c.monoFonts.clear();
    ++c.styleVersion;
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
    ThemeCache& c = themeCache();
    if (c.sysDarkValid) {
        return c.sysDark;
    }
#ifdef Q_OS_WIN
    const QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    c.sysDark = personalize.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0;
#else
    c.sysDark = false;
#endif
    c.sysDarkValid = true;
    return c.sysDark;
}

} // namespace

namespace detail {

quint64 styleCacheVersion()
{
    return themeCache().styleVersion;
}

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
        c.mode = parseMode(settingsstore::readCachedValue(
            QString::fromLatin1(kThemeModeKey), QStringLiteral("system")).toString());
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
    settingsstore::writeCachedValue(QString::fromLatin1(kThemeModeKey), modeKey(mode), true);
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
        c.accentMode = parseAccentMode(settingsstore::readCachedValue(
            QString::fromLatin1(kAccentModeKey), QStringLiteral("brand")).toString());
        c.accentModeValid = true;
    }
    return c.accentMode;
}

void setAccentMode(AccentMode mode)
{
    settingsstore::writeCachedValue(QString::fromLatin1(kAccentModeKey), accentModeKey(mode), true);
    clearThemeCache();
    QPixmapCache::clear();
}

bool classicMenu()
{
    ThemeCache& c = themeCache();
    if (!c.classicMenuValid) {
        c.classicMenuEnabled = settingsstore::readCachedValue(
            QString::fromLatin1(kClassicMenuKey), false).toBool();
        c.classicMenuValid = true;
    }
    return c.classicMenuEnabled;
}

void setClassicMenu(bool enabled)
{
    settingsstore::writeCachedValue(QString::fromLatin1(kClassicMenuKey), enabled, true);
    ThemeCache& c = themeCache();
    c.classicMenuEnabled = enabled;
    c.classicMenuValid = true;
}

QString startupPage()
{
    ThemeCache& c = themeCache();
    if (!c.startupPageValid) {
        c.startupPageValue = normalizeStartupPage(settingsstore::readCachedValue(
            QString::fromLatin1(kStartupPageKey), workflowid::id(workflowid::kHome)).toString());
        c.startupPageValid = true;
    }
    return c.startupPageValue;
}

void setStartupPage(const QString& page)
{
    const QString norm = normalizeStartupPage(page);
    settingsstore::writeCachedValue(QString::fromLatin1(kStartupPageKey), norm, true);
    ThemeCache& c = themeCache();
    c.startupPageValue = norm;
    c.startupPageValid = true;
}

bool smoothScrolling()
{
    ThemeCache& c = themeCache();
    if (!c.smoothValid) {
        c.smoothEnabled = settingsstore::readCachedValue(
            QString::fromLatin1(kSmoothScrollKey), true).toBool();
        c.smoothValid = true;
    }
    return c.smoothEnabled;
}

void setSmoothScrolling(bool enabled)
{
    settingsstore::writeCachedValue(QString::fromLatin1(kSmoothScrollKey), enabled, true);
    ThemeCache& c = themeCache();
    c.smoothEnabled = enabled;
    c.smoothValid = true;
}

bool singleInstance()
{
    ThemeCache& c = themeCache();
    if (!c.singleInstanceValid) {
        c.singleInstanceEnabled = settingsstore::readSingleInstance();
        c.singleInstanceValid = true;
    }
    return c.singleInstanceEnabled;
}

void setSingleInstance(bool enabled)
{
    settingsstore::writeSingleInstance(enabled);
    ThemeCache& c = themeCache();
    c.singleInstanceEnabled = enabled;
    c.singleInstanceValid = true;
}

QString monoFontFamily()
{
    ThemeCache& c = themeCache();
    if (!c.monoFamilyValid) {
        c.monoFamily = settingsstore::readCachedValue(
            QString::fromLatin1(kMonoFontKey)).toString().trimmed();
        c.monoFamilyValid = true;
    }
    return c.monoFamily;
}

void setMonoFontFamily(const QString& family)
{
    const QString trimmed = family.trimmed();
    if (trimmed.isEmpty()) {
        settingsstore::removeCachedKey(QString::fromLatin1(kMonoFontKey), true);
    } else {
        settingsstore::writeCachedValue(QString::fromLatin1(kMonoFontKey), trimmed, true);
    }
    clearThemeCache();
}

int monoFontSize()
{
    ThemeCache& c = themeCache();
    if (!c.monoSizeValid) {
        const int val = settingsstore::readCachedValue(
            QString::fromLatin1(kMonoSizeKey), 10).toInt();
        c.monoSize = qBound(8, val, 24);
        c.monoSizeValid = true;
    }
    return c.monoSize;
}

void setMonoFontSize(int pointSize)
{
    settingsstore::writeCachedValue(QString::fromLatin1(kMonoSizeKey), qBound(8, pointSize, 24), true);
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
        tk.textDisabled = QColor(QStringLiteral("#84848A"));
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
        tk.dangerText = QColor(QStringLiteral("#FF9B95"));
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

void invalidateCaches()
{
    clearThemeCache();
    themeCache().sysDarkValid = false;
    detail::clearPaletteAndShortcutCaches();
}

void invalidateSystemDarkCache()
{
    ThemeCache& c = themeCache();
    c.sysDarkValid = false;
    c.sysAccentValid = false;
    c.tokensValid[0] = false;
    c.tokensValid[1] = false;
    ++c.styleVersion;
}

void applyThemeToApplication(QApplication& app, bool dark)
{
    if (!app.property("bfcPixmapCacheConfigured").toBool()) {
        QPixmapCache::setCacheLimit(48 * 1024);
        app.setProperty("bfcPixmapCacheConfigured", true);
    }
    const quint64 ver = detail::styleCacheVersion();
    const bool alreadyApplied =
        app.property("bfcAppliedQssDark").isValid()
        && app.property("bfcAppliedQssDark").toBool() == dark
        && app.property("bfcAppliedQssVersion").toULongLong() == ver
        && !app.styleSheet().isEmpty();
    if (alreadyApplied) {
        return;
    }
    app.setPalette(buildPalette(dark));
    app.setStyleSheet(buildStyleSheet(dark));
    app.setProperty("bfcAppliedQssDark", dark);
    app.setProperty("bfcAppliedQssVersion", static_cast<qulonglong>(ver));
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
    applyThemeToApplication(app, dark);
    installDialogFrameHook(app);
    refreshTopLevelFrames(dark);
}

} // namespace apptheme
