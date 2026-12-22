#include "apptheme.h"
#include "settingsstore.h"

#include <QApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QLibrary>
#include <QPair>
#include <QPainter>
#include <QPixmapCache>
#include <QQuickImageProvider>
#include <QSet>
#include <QSettings>
#include <QStyleHints>
#include <QSvgRenderer>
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

QColor blendColors(const QColor& base, const QColor& overlay, qreal ratio)
{
    const qreal t = std::clamp(ratio, 0.0, 1.0);
    return QColor(
        qRound((base.redF() * (1.0 - t) + overlay.redF() * t) * 255.0),
        qRound((base.greenF() * (1.0 - t) + overlay.greenF() * t) * 255.0),
        qRound((base.blueF() * (1.0 - t) + overlay.blueF() * t) * 255.0));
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
    return QColor(QStringLiteral("#2563EB"));
}

QColor clampAccentContrast(const QColor& base, bool dark, bool forFill)
{
    float h = 0.0f;
    float s = 0.0f;
    float l = 0.0f;
    base.toHsl().getHslF(&h, &s, &l);
    if (h < 0.0f) {
        h = 221.0f / 360.0f;
        s = 0.83f;
    }
    s = std::clamp(s, 0.35f, 0.85f);
    if (forFill) {
        float curL = std::clamp(l, 0.38f, 0.50f);
        QColor c = QColor::fromHslF(h, s, curL);
        while (relativeLuminance(c) > 0.22 && curL > 0.25f) {
            curL -= 0.03f;
            c = QColor::fromHslF(h, s, curL);
        }
        return QColor(c.red(), c.green(), c.blue());
    }
    if (dark) {
        const QColor c = QColor::fromHslF(h, std::clamp(s, 0.50f, 0.90f), std::clamp(l, 0.64f, 0.72f));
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

bool systemPrefersDark()
{
    if (QGuiApplication::instance()) {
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

void setMode(Mode mode)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kThemeModeKey), modeKey(mode));
    settings.remove(QStringLiteral("appearance/darkTheme"));
    settings.sync();
    clearThemeCache();
    QPixmapCache::clear();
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
        tk.canvas = QColor(QStringLiteral("#0F1115"));
        tk.surface = QColor(QStringLiteral("#161920"));
        tk.elevated = QColor(QStringLiteral("#1D212A"));
        tk.sunken = QColor(QStringLiteral("#12151B"));
        tk.border = QColor(QStringLiteral("#262B36"));
        tk.borderStrong = QColor(QStringLiteral("#343B49"));
        tk.textPrimary = QColor(QStringLiteral("#E8ECF4"));
        tk.textSecondary = QColor(QStringLiteral("#CBD5E1"));
        tk.textMuted = QColor(QStringLiteral("#94A3B8"));
        tk.textDisabled = QColor(QStringLiteral("#64748B"));
        tk.accent = useSystemAccent
            ? clampAccentContrast(sysAccent, true, false)
            : QColor(QStringLiteral("#60A5FA"));
        tk.accentFill = useSystemAccent
            ? clampAccentContrast(sysAccent, true, true)
            : QColor(QStringLiteral("#2563EB"));
        tk.accentHover = blendColors(tk.accentFill, Qt::white, 0.14);
        tk.accentPressed = blendColors(tk.accentFill, Qt::black, 0.16);
        tk.accentSoft = blendColors(tk.surface, tk.accent, 0.18);
        tk.accentBorder = blendColors(tk.borderStrong, tk.accent, 0.42);
    } else {
        tk.canvas = QColor(QStringLiteral("#F6F7F9"));
        tk.surface = QColor(QStringLiteral("#FFFFFF"));
        tk.elevated = QColor(QStringLiteral("#F1F4F8"));
        tk.sunken = QColor(QStringLiteral("#ECEFF4"));
        tk.border = QColor(QStringLiteral("#E2E8F0"));
        tk.borderStrong = QColor(QStringLiteral("#CBD5E1"));
        tk.textPrimary = QColor(QStringLiteral("#1E293B"));
        tk.textSecondary = QColor(QStringLiteral("#475569"));
        tk.textMuted = QColor(QStringLiteral("#64748B"));
        tk.textDisabled = QColor(QStringLiteral("#94A3B8"));
        tk.accent = useSystemAccent
            ? clampAccentContrast(sysAccent, false, false)
            : QColor(QStringLiteral("#2563EB"));
        tk.accentFill = useSystemAccent
            ? clampAccentContrast(sysAccent, false, true)
            : QColor(QStringLiteral("#2563EB"));
        tk.accentHover = blendColors(tk.accentFill, Qt::black, 0.12);
        tk.accentPressed = blendColors(tk.accentFill, Qt::black, 0.24);
        tk.accentSoft = blendColors(tk.surface, tk.accent, 0.11);
        tk.accentBorder = blendColors(tk.borderStrong, tk.accent, 0.45);
    }
    c.tkCache[slot] = tk;
    c.tokensValid[slot] = true;
    return tk;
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
    clearThemeCache();
    const Tokens tk = tokens(dark);
    QPalette palette;
    palette.setColor(QPalette::Window, tk.canvas);
    palette.setColor(QPalette::WindowText, tk.textPrimary);
    palette.setColor(QPalette::Base, tk.surface);
    palette.setColor(QPalette::AlternateBase, tk.elevated);
    palette.setColor(QPalette::ToolTipBase, tk.elevated);
    palette.setColor(QPalette::ToolTipText, tk.textPrimary);
    palette.setColor(QPalette::Text, tk.textPrimary);
    palette.setColor(QPalette::PlaceholderText, tk.textMuted);
    palette.setColor(QPalette::Button, dark ? tk.elevated : tk.surface);
    palette.setColor(QPalette::ButtonText, tk.textPrimary);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, tk.accent);
    const QColor selectBg = blendColors(tk.surface, tk.accent, dark ? 0.34 : 0.24);
    palette.setColor(QPalette::Highlight, selectBg);
    palette.setColor(QPalette::HighlightedText, tk.textPrimary);
    palette.setColor(QPalette::Mid, tk.border);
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
    }
    return QStringLiteral("different");
}

QColor defaultDiffColor(DiffColorRole role, bool dark)
{
    switch (role) {
    case DiffColorRole::Equal:     return dark ? QColor(24, 48, 36) : QColor(225, 245, 230);
    case DiffColorRole::Different: return dark ? QColor(68, 32, 38) : QColor(255, 224, 228);
    case DiffColorRole::LeftOnly:  return dark ? QColor(58, 42, 24) : QColor(255, 236, 208);
    case DiffColorRole::RightOnly: return dark ? QColor(26, 48, 72) : QColor(218, 238, 255);
    case DiffColorRole::Conflict:  return dark ? QColor(82, 34, 58) : QColor(255, 214, 236);
    case DiffColorRole::MinorDiff: return dark ? QColor(42, 46, 56) : QColor(238, 242, 248);
    }
    return dark ? QColor(68, 32, 38) : QColor(255, 224, 228);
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

namespace {

#ifdef Q_OS_WIN
quint32 qssWindowsBuildNumber()
{
    static const quint32 build = []() -> quint32 {
        using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOEXW*);
        QLibrary ntdll(QStringLiteral("ntdll"));
        auto* getVer = reinterpret_cast<RtlGetVersionFn>(ntdll.resolve("RtlGetVersion"));
        if (!getVer) {
            return 0;
        }
        OSVERSIONINFOEXW info = {};
        info.dwOSVersionInfoSize = sizeof(info);
        if (getVer(&info) == 0) {
            return static_cast<quint32>(info.dwBuildNumber);
        }
        return 0;
    }();
    return build;
}
#endif

QColor qssBlendColors(const QColor& base, const QColor& overlay, qreal ratio)
{
    const qreal t = std::clamp(ratio, 0.0, 1.0);
    return QColor(
        qRound((base.redF() * (1.0 - t) + overlay.redF() * t) * 255.0),
        qRound((base.greenF() * (1.0 - t) + overlay.greenF() * t) * 255.0),
        qRound((base.blueF() * (1.0 - t) + overlay.blueF() * t) * 255.0));
}

} // namespace

QString buildStyleSheet(bool dark)
{
    const Tokens tk = tokens(dark);
    const QColor hoverSurface = dark ? QColor(QStringLiteral("#232834")) : QColor(QStringLiteral("#F1F5F9"));
    const QColor selectBg = qssBlendColors(tk.surface, tk.accent, dark ? 0.34 : 0.24);
    const QColor pressedSurface = dark ? QColor(QStringLiteral("#2B3240")) : QColor(QStringLiteral("#E2E8F0"));
    const QColor tabBarBg = dark ? QColor(QStringLiteral("#12151B")) : QColor(QStringLiteral("#ECEFF4"));
    const QColor rightBadge = dark ? QColor(QStringLiteral("#0D9488")) : QColor(QStringLiteral("#0F766E"));
    const QColor scrollHandle = dark ? QColor(QStringLiteral("#3B4252")) : QColor(QStringLiteral("#CBD5E1"));
    const QColor scrollHover = dark ? QColor(QStringLiteral("#525D73")) : QColor(QStringLiteral("#94A3B8"));
    const QColor progressChunk = dark ? tk.accentFill : tk.accent;
    const QColor dangerBg = dark ? QColor(QStringLiteral("#2A181B")) : QColor(QStringLiteral("#FFFFFF"));
    const QColor dangerHover = dark ? QColor(QStringLiteral("#3A1F24")) : QColor(QStringLiteral("#FEF2F2"));
    const QColor dangerPressed = dark ? QColor(QStringLiteral("#4A262D")) : QColor(QStringLiteral("#FEE2E2"));
    const QColor dangerText = dark ? QColor(QStringLiteral("#FCA5A5")) : QColor(QStringLiteral("#DC2626"));
    const QColor dangerBorder = dark ? QColor(QStringLiteral("#7F1D1D")) : QColor(QStringLiteral("#FECACA"));

    QString qss = QStringLiteral(
        "QWidget { color: {{TEXT_PRIMARY}}; }"
        "QMainWindow, QDialog, QWidget[compareShellPage=\"true\"] { background: {{CANVAS}}; color: {{TEXT_PRIMARY}}; }"
        "QToolTip { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 4px 8px; }"
        "QMenuBar { background: {{CANVAS}}; color: {{TEXT_PRIMARY}}; border-bottom: 1px solid {{BORDER}}; padding: 1px 6px; }"
        "QMenuBar::item { padding: 2px 8px; border-radius: 5px; background: transparent; }"
        "QMenuBar::item:selected { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QMenu { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 6px 28px 6px 12px; border-radius: 5px; }"
        "QMenu::item:selected { background: {{ACCENT_SOFT}}; color: {{ACCENT}}; }"
        "QMenu::item:disabled { color: {{TEXT_DISABLED}}; }"
        "QMenu::separator { height: 1px; background: {{BORDER}}; margin: 4px 8px; }"
        "QTabWidget::pane { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; }"
        "QTabBar::tab { background: transparent; color: {{TEXT_MUTED}}; border: 0; border-bottom: 2px solid transparent; padding: 6px 14px; }"
        "QTabBar::tab:hover { color: {{TEXT_PRIMARY}}; background: {{HOVER}}; border-top-left-radius: 6px; border-top-right-radius: 6px; }"
        "QTabBar::tab:selected { color: {{ACCENT}}; border-bottom: 2px solid {{ACCENT}}; font-weight: 600; }"
        "QTextEdit, QPlainTextEdit, QTextBrowser { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER}}; border-radius: 6px; padding: 5px; selection-background-color: {{ACCENT_SOFT}}; selection-color: {{TEXT_PRIMARY}}; }"
        "QToolBar#mainToolBar { background: {{ELEVATED}}; border: 0; border-bottom: 1px solid {{BORDER}}; spacing: 3px; padding: 3px 8px; }"
        "QToolBar#mainToolBar::separator { width: 1px; background: {{BORDER}}; margin: 4px 4px; }"
        "QToolBar#mainToolBar QToolButton { min-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 2px 7px; font-size: 8.5pt; color: {{TEXT_SECONDARY}}; background: transparent; }"
        "QToolBar#mainToolBar QToolButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolBar#mainToolBar QToolButton:pressed:enabled { background: {{PRESSED}}; border-color: {{BORDER_STRONG}}; }"
        "QToolBar#mainToolBar QToolButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT}}; border-color: {{ACCENT_BORDER}}; }"
        "QToolBar#mainToolBar QToolButton:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QWidget#mainTitleBar { background: {{TAB_BG}}; border-bottom: 1px solid {{BORDER}}; }"
        "QToolButton#mainMenuButton, QToolButton#newTabButton, QToolButton#titleThemeButton { border: 1px solid transparent; border-radius: 6px; background: transparent; padding: 0px; min-height: 0px; }"
        "QToolButton#mainMenuButton:hover:enabled, QToolButton#newTabButton:hover:enabled, QToolButton#titleThemeButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER}}; }"
        "QToolButton#mainMenuButton:pressed:enabled, QToolButton#newTabButton:pressed:enabled, QToolButton#titleThemeButton:pressed:enabled { background: {{PRESSED}}; }"
        "QToolButton#mainMenuButton::menu-indicator, QToolButton#newTabButton::menu-indicator { width: 0px; height: 0px; }"
        "QToolButton#homeTabButton { border: 1px solid transparent; border-bottom: 0; border-top-left-radius: 7px; border-top-right-radius: 7px; background: transparent; color: {{TEXT_MUTED}}; padding: 3px 10px; margin-top: 4px; min-height: 28px; }"
        "QToolButton#homeTabButton:hover:!checked { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolButton#homeTabButton:checked { background: {{SURFACE}}; color: {{ACCENT}}; border-color: {{BORDER}}; border-top: 2px solid {{ACCENT}}; padding-top: 2px; font-weight: 600; }"
        "QToolButton#titleSearchButton { background: {{SURFACE}}; color: {{TEXT_MUTED}}; border: 1px solid {{BORDER}}; border-radius: 6px; padding: 2px 8px; min-height: 22px; max-height: 24px; font-size: 8.5pt; }"
        "QToolButton#titleSearchButton:hover { background: {{HOVER}}; border-color: {{BORDER_STRONG}}; color: {{TEXT_PRIMARY}}; }"
        "QTabBar#sessionTabs { background: transparent; border-bottom: 0; }"
        "QTabBar#sessionTabs::tab { background: transparent; color: {{TEXT_MUTED}}; border: 1px solid transparent; border-bottom: 0; border-top-left-radius: 7px; border-top-right-radius: 7px; min-width: 112px; max-width: 260px; padding: 4px 10px 4px 16px; margin-left: 2px; margin-top: 4px; }"
        "QTabBar#sessionTabs::tab:hover:!selected { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QTabBar#sessionTabs::tab:selected { background: {{SURFACE}}; color: {{ACCENT}}; border-color: {{BORDER}}; border-top: 2px solid {{ACCENT}}; border-bottom: 1px solid {{SURFACE}}; padding: 3px 10px 4px 16px; font-weight: 600; }"
        "QToolButton#sessionTabCloseButton { min-width: 18px; max-width: 18px; min-height: 18px; max-height: 18px; padding: 0px; margin: 0px; border: 1px solid transparent; border-radius: 4px; background: transparent; }"
        "QToolButton#sessionTabCloseButton:hover { background: {{PRESSED}}; border-color: {{BORDER}}; }"
        "QFrame#pathFrame { background: {{ELEVATED}}; border-bottom: 1px solid {{BORDER}}; }"
        "QFrame#leftPathPane, QFrame#rightPathPane { background: transparent; border: 0; }"
        "QFrame#pathPane { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 6px; }"
        "QWidget[compareShellSection=\"header\"] { background: {{ELEVATED}}; }"
        "QWidget[compareShellSection=\"command\"] { background: {{ELEVATED}}; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[compareShellSection=\"path\"] { background: {{SURFACE}}; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[compareShellSection=\"content\"] { background: {{CANVAS}}; }"
        "QWidget[compareShellSection=\"status\"], QWidget#sessionStatusBar { background: {{ELEVATED}}; border-top: 1px solid {{BORDER}}; }"
        "QWidget#sessionStatusBar QLabel[statusRole=\"true\"] { background: transparent; border: none; border-radius: 0; padding: 0 6px; color: {{TEXT_SECONDARY}}; font-size: 12px; }"
        "QFrame#textStatusBar { background: {{ELEVATED}}; border-top: 1px solid {{BORDER}}; border-left: 0; border-right: 0; border-bottom: 0; }"
        "QWidget[surfacePane=\"true\"] { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; }"
        "QLabel[paneHeader=\"true\"] { color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QLabel[sessionPathLabel=\"true\"] { color: {{TEXT_SECONDARY}}; font-weight: 600; }"
        "QLineEdit[sessionPathEdit=\"true\"], QComboBox[sessionPathEdit=\"true\"] { border-radius: 6px; padding-left: 7px; padding-right: 7px; }"
        "QAbstractButton[sessionPathBrowse=\"true\"] { min-width: 22px; min-height: 20px; padding: 0px; border-radius: 5px; }"
        "QWidget#sessionPathBar QToolButton { min-width: 0px; min-height: 20px; padding: 0px; border-radius: 5px; }"
        "QLabel#pairedDifferencePosition, QLabel#textEncodingCapsule { color: {{TEXT_MUTED}}; font-size: 8.5pt; padding: 1px 6px; }"
        "QAbstractButton[filterPill=\"true\"] { min-height: 22px; max-height: 22px; border-radius: 11px; padding: 0px 10px; }"
        "QFrame#textFindBar, QFrame#hexSearchBar { background: {{ELEVATED}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 8px; margin: 2px 6px; }"
        "QAbstractButton[filterPill=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT}}; border-color: {{ACCENT_BORDER}}; font-weight: 600; }"
        "QLabel#sideBadge, QLabel#folderLeftPathSideBadge, QLabel#textLeftPathSideBadge { background: {{ACCENT_FILL}}; color: #ffffff; border-radius: 5px; font-weight: 700; min-width: 22px; max-width: 22px; qproperty-alignment: AlignCenter; }"
        "QLabel#folderRightPathSideBadge, QLabel#textRightPathSideBadge { background: {{RIGHT_BADGE}}; color: #ffffff; border-radius: 5px; font-weight: 700; min-width: 22px; max-width: 22px; qproperty-alignment: AlignCenter; }"
        "QFrame#ruleFrame { background: {{ELEVATED}}; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[sessionSection=\"commandBar\"] QPushButton, QWidget[sessionSection=\"commandBar\"] QToolButton, ResponsiveCommandBar QPushButton, ResponsiveCommandBar QToolButton { min-width: 0px; min-height: 22px; border-radius: 6px; padding: 1px 7px; }"
        "QWidget#sessionPathBar QLineEdit, QWidget#sessionPathBar QComboBox { min-height: 20px; padding: 1px 6px; }"
        "QWidget#mergeConflictActions QPushButton { min-width: 0px; min-height: 22px; padding: 1px 6px; }"
        "QFrame#legendFrame { background: {{ELEVATED}}; border-bottom: 1px solid {{BORDER}}; }"
        "QLabel#viewModeLabel { color: {{TEXT_MUTED}}; font-weight: 600; }"
        "QLabel#paneInfoLabel { color: {{TEXT_MUTED}}; background: {{ELEVATED}}; border: 1px solid {{BORDER}}; border-bottom: 0; font-size: 8pt; padding: 3px 8px; }"
        "QWidget#folderSyncPreview { background: {{ACCENT_SOFT}}; border: 1px solid {{ACCENT_BORDER}}; border-radius: 6px; }"
        "QWidget#folderSyncPreview QLabel { color: {{TEXT_PRIMARY}}; background: transparent; }"
        "QWidget#textLeftRuler, QWidget#textRightRuler { background: {{ELEVATED}}; border-top: 1px solid {{BORDER}}; }"
        "QWidget#textLeftRuler QLabel, QWidget#textRightRuler QLabel { background: transparent; color: {{TEXT_MUTED}}; }"
        "QLabel[textLineDetail=\"true\"] { background: {{ELEVATED}}; border-top: 1px solid {{BORDER}}; padding-left: 42px; color: {{TEXT_PRIMARY}}; }"
        "QLabel[textStatusSegment=\"true\"] { border-left: 1px solid {{BORDER}}; padding-left: 6px; }"
        "QWidget#textCustomTitleBar { background: {{ELEVATED}}; border: 1px solid {{BORDER}}; border-bottom: 0; }"
        "QLabel#textCustomTitle { color: {{TEXT_PRIMARY}}; padding-left: 4px; }"
        "QToolButton[titleButton=\"true\"] { border: 0; border-radius: 0px; background: transparent; color: {{TEXT_PRIMARY}}; font-size: 12px; padding: 0px; min-height: 0px; }"
        "QToolButton[titleButton=\"true\"]:hover { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolButton#textTitleClose:hover { background: #dc2626; color: #ffffff; }"
        "QGroupBox { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; margin-top: 14px; padding: 14px; font-weight: 600; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 5px; color: {{TEXT_PRIMARY}}; }"
        "QLabel { color: {{TEXT_SECONDARY}}; }"
        "QLabel[dialogTitle=\"true\"] { font-size: 14pt; font-weight: 700; color: {{TEXT_PRIMARY}}; }"
        "QLineEdit { min-height: 24px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 2px 8px; selection-background-color: {{ACCENT_FILL}}; selection-color: #ffffff; }"
        "QLineEdit:hover:enabled { border-color: {{TEXT_MUTED}}; }"
        "QLineEdit:focus:enabled { border: 2px solid {{ACCENT}}; padding: 1px 7px; }"
        "QLineEdit:disabled { background: {{SUNKEN}}; color: {{TEXT_DISABLED}}; border-color: {{BORDER}}; }"
        "QComboBox, QSpinBox, QDoubleSpinBox { min-height: 24px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 2px 8px; }"
        "QComboBox:hover:enabled, QSpinBox:hover:enabled, QDoubleSpinBox:hover:enabled { border-color: {{TEXT_MUTED}}; }"
        "QComboBox:focus:enabled, QSpinBox:focus:enabled, QDoubleSpinBox:focus:enabled { border: 2px solid {{ACCENT}}; padding: 1px 7px; }"
        "QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { background: {{SUNKEN}}; color: {{TEXT_DISABLED}}; border-color: {{BORDER}}; }"
        "QComboBox QAbstractItemView { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; selection-background-color: {{ACCENT_SOFT}}; selection-color: {{ACCENT}}; }"
        "QWidget QToolButton { min-height: 24px; border: 1px solid {{BORDER}}; border-radius: 6px; padding: 2px 8px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton[popupMode=\"1\"] { padding-right: 22px; }"
        "QWidget QToolButton[popupMode=\"2\"] { padding-right: 18px; }"
        "QToolButton::menu-indicator { width: 10px; height: 10px; subcontrol-position: right center; subcontrol-origin: padding; right: 5px; }"
        "QWidget QToolButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER_STRONG}}; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton:pressed:enabled { background: {{PRESSED}}; color: {{ACCENT}}; }"
        "QWidget QToolButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT}}; border-color: {{ACCENT_BORDER}}; }"
        "QWidget QToolButton:disabled { color: {{TEXT_DISABLED}}; background: {{SUNKEN}}; border-color: {{BORDER}}; }"
        "QToolButton[sectionToggle=\"true\"] { min-height: 24px; background: transparent; color: {{TEXT_SECONDARY}}; border: 1px solid transparent; border-radius: 6px; padding: 2px 8px; }"
        "QToolButton[sectionToggle=\"true\"]:hover:enabled { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; border-color: {{BORDER}}; }"
        "QToolButton[sectionToggle=\"true\"]:pressed:enabled { background: {{PRESSED}}; color: {{ACCENT}}; border-color: {{ACCENT_BORDER}}; }"
        "QToolButton[sectionToggle=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT}}; border-color: {{ACCENT_BORDER}}; }"
        "QToolButton[sectionToggle=\"true\"]:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QAbstractItemView { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; alternate-background-color: {{ELEVATED}}; gridline-color: {{BORDER}}; border: 1px solid {{BORDER}}; border-radius: 6px; selection-background-color: {{SELECT_BG}}; selection-color: {{TEXT_PRIMARY}}; }"
        "QHeaderView::section { background: {{ELEVATED}}; color: {{TEXT_MUTED}}; border: 0; border-right: 1px solid {{BORDER}}; border-bottom: 1px solid {{BORDER}}; padding: 5px 8px; font-weight: 600; }"
        "QCheckBox { color: {{TEXT_SECONDARY}}; spacing: 6px; }"
        "QCheckBox:hover:enabled { color: {{TEXT_PRIMARY}}; }"
        "QCheckBox:focus:enabled { color: {{ACCENT}}; }"
        "QCheckBox:disabled { color: {{TEXT_DISABLED}}; }"
        "QPushButton { min-width: 68px; min-height: 28px; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 2px 10px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[compactAction=\"true\"] { min-width: 44px; padding-left: 6px; padding-right: 6px; }"
        "QPushButton:hover:enabled { background: {{HOVER}}; border-color: {{TEXT_MUTED}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton:pressed:enabled { background: {{PRESSED}}; }"
        "QPushButton#primaryButton:enabled, QPushButton[primaryAction=\"true\"]:enabled { background: {{ACCENT_FILL}}; color: #ffffff; border-color: {{ACCENT_FILL}}; font-weight: 600; }"
        "QPushButton#primaryButton:hover:enabled, QPushButton[primaryAction=\"true\"]:hover:enabled { background: {{ACCENT_HOVER}}; border-color: {{ACCENT_HOVER}}; color: #ffffff; }"
        "QPushButton#primaryButton:pressed:enabled, QPushButton[primaryAction=\"true\"]:pressed:enabled { background: {{ACCENT_PRESSED}}; }"
        "QPushButton#cancelButton:enabled { background: #dc2626; color: #ffffff; border-color: #dc2626; }"
        "QPushButton#cancelButton:pressed:enabled { background: #b91c1c; }"
        "QPushButton[dangerAction=\"true\"]:enabled { background: {{DANGER_BG}}; color: {{DANGER_TEXT}}; border-color: {{DANGER_BORDER}}; }"
        "QPushButton[dangerAction=\"true\"]:enabled:hover { background: {{DANGER_HOVER}}; border-color: {{DANGER_TEXT}}; }"
        "QPushButton[dangerAction=\"true\"]:pressed:enabled { background: {{DANGER_PRESSED}}; }"
        "QPushButton:disabled { color: {{TEXT_DISABLED}}; background: {{SUNKEN}}; border-color: {{BORDER}}; }"
        "QLabel[statusRole=\"true\"] { background: {{ACCENT_SOFT}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{ACCENT_BORDER}}; border-radius: 6px; padding: 5px 9px; }"
        "QLabel#reportTitle { color: {{TEXT_PRIMARY}}; font-size: 18pt; font-weight: 700; }"
        "QFrame#reportSummary, QFrame#reportFiles { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; }"
        "QLabel[reportValue=\"true\"] { color: {{ACCENT}}; font-weight: 600; }"
        "QProgressBar { height: 16px; border: 1px solid {{BORDER}}; border-radius: 6px; background: {{ELEVATED}}; text-align: center; color: {{TEXT_SECONDARY}}; font-size: 11px; font-weight: 600; }"
        "QProgressBar::chunk { background: {{PROGRESS_CHUNK}}; border-radius: 5px; }"
        "HexViewWidget { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 6px; color: {{TEXT_PRIMARY}}; }"
        "QSplitter::handle { background: {{BORDER}}; }"
        "QSplitter::handle:horizontal { width: 6px; border-left: 2px solid {{CANVAS}}; border-right: 3px solid {{CANVAS}}; }"
        "QSplitter::handle:vertical { height: 6px; border-top: 2px solid {{CANVAS}}; border-bottom: 3px solid {{CANVAS}}; }"
        "QSplitter::handle:hover, QSplitter::handle:pressed { background: {{ACCENT}}; border-color: {{ACCENT_SOFT}}; }"
        "QSplitter#comparisonSplitter::handle { background: {{BORDER_STRONG}}; width: 6px; border-left: 2px solid {{CANVAS}}; border-right: 2px solid {{CANVAS}}; }"
        "QSplitter#textPaneSplitter::handle:horizontal { width: 18px; border: none; background: transparent; }"
        "QSplitter#textPaneSplitter::handle:hover, QSplitter#textPaneSplitter::handle:pressed { background: transparent; border: none; }"
        "QStatusBar { background: {{ELEVATED}}; border-top: 1px solid {{BORDER}}; color: {{TEXT_MUTED}}; }"
        "QScrollBar:vertical { background: transparent; width: 10px; margin: 2px 0px; }"
        "QScrollBar::handle:vertical { background: {{SCROLL_HANDLE}}; min-height: 28px; border-radius: 3px; margin: 0px 2px; }"
        "QScrollBar::handle:vertical:hover { background: {{SCROLL_HOVER}}; border-radius: 5px; margin: 0px 0px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical, QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; height: 0px; }"
        "QScrollBar:horizontal { background: transparent; height: 10px; margin: 0px 2px; }"
        "QScrollBar::handle:horizontal { background: {{SCROLL_HANDLE}}; min-width: 28px; border-radius: 3px; margin: 2px 0px; }"
        "QScrollBar::handle:horizontal:hover { background: {{SCROLL_HOVER}}; border-radius: 5px; margin: 0px 0px; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal, QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; width: 0px; }"
    );

    const QPair<const char*, QString> replacements[] = {
        {"{{CANVAS}}", tk.canvas.name()},
        {"{{SURFACE}}", tk.surface.name()},
        {"{{ELEVATED}}", tk.elevated.name()},
        {"{{SUNKEN}}", tk.sunken.name()},
        {"{{BORDER}}", tk.border.name()},
        {"{{BORDER_STRONG}}", tk.borderStrong.name()},
        {"{{TEXT_PRIMARY}}", tk.textPrimary.name()},
        {"{{TEXT_SECONDARY}}", tk.textSecondary.name()},
        {"{{TEXT_MUTED}}", tk.textMuted.name()},
        {"{{TEXT_DISABLED}}", tk.textDisabled.name()},
        {"{{ACCENT}}", tk.accent.name()},
        {"{{ACCENT_FILL}}", tk.accentFill.name()},
        {"{{ACCENT_HOVER}}", tk.accentHover.name()},
        {"{{ACCENT_PRESSED}}", tk.accentPressed.name()},
        {"{{ACCENT_SOFT}}", tk.accentSoft.name()},
        {"{{SELECT_BG}}", selectBg.name()},
        {"{{ACCENT_BORDER}}", tk.accentBorder.name()},
        {"{{HOVER}}", hoverSurface.name()},
        {"{{PRESSED}}", pressedSurface.name()},
        {"{{TAB_BG}}", tabBarBg.name()},
        {"{{RIGHT_BADGE}}", rightBadge.name()},
        {"{{SCROLL_HANDLE}}", scrollHandle.name()},
        {"{{SCROLL_HOVER}}", scrollHover.name()},
        {"{{PROGRESS_CHUNK}}", progressChunk.name()},
        {"{{DANGER_BG}}", dangerBg.name()},
        {"{{DANGER_HOVER}}", dangerHover.name()},
        {"{{DANGER_PRESSED}}", dangerPressed.name()},
        {"{{DANGER_TEXT}}", dangerText.name()},
        {"{{DANGER_BORDER}}", dangerBorder.name()}
    };
    for (const auto& pair : replacements) {
        qss.replace(QLatin1String(pair.first), pair.second);
    }
    return qss;
}

void applyWindowFrame(QWidget* window, bool dark)
{
#ifdef Q_OS_WIN
    if (!window || !window->testAttribute(Qt::WA_WState_Created)) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(
            dwm.resolve("DwmSetWindowAttribute"));
    }();
    if (!setAttr) {
        return;
    }
    const BOOL value = dark ? TRUE : FALSE;
    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaUseImmersiveDarkModeLegacy = 19;
    if (FAILED(setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &value, sizeof(value)))) {
        setAttr(hwnd, kDwmwaUseImmersiveDarkModeLegacy, &value, sizeof(value));
    }
    if (qssWindowsBuildNumber() >= 22000) {
        constexpr DWORD kDwmwaWindowCornerPreference = 33;
        constexpr DWORD kDwmwcpRound = 2;
        const DWORD corner = kDwmwcpRound;
        setAttr(hwnd, kDwmwaWindowCornerPreference, &corner, sizeof(corner));
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}

void applyMainChrome(QWidget* window, bool dark)
{
    applyWindowFrame(window, dark);
#ifdef Q_OS_WIN
    if (!window || !window->testAttribute(Qt::WA_WState_Created)
        || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    const quint32 build = qssWindowsBuildNumber();
    if (build < 22000) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    struct DwmMargins {
        int cxLeftWidth;
        int cxRightWidth;
        int cyTopHeight;
        int cyBottomHeight;
    };
    using DwmExtendFrameFn = HRESULT(WINAPI*)(HWND, const DwmMargins*);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(
            dwm.resolve("DwmSetWindowAttribute"));
    }();
    static DwmExtendFrameFn extendFrame = []() -> DwmExtendFrameFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmExtendFrameFn>(
            dwm.resolve("DwmExtendFrameIntoClientArea"));
    }();
    if (setAttr) {
        const Tokens tk = tokens(dark);
        constexpr DWORD kDwmwaBorderColor = 34;
        const COLORREF borderColor = RGB(tk.border.red(), tk.border.green(), tk.border.blue());
        setAttr(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));
        if (build >= 22621) {
            constexpr DWORD kDwmwaSystemBackdropType = 38;
            constexpr DWORD kDwmsbtTabbedWindow = 4;
            const DWORD backdrop = kDwmsbtTabbedWindow;
            setAttr(hwnd, kDwmwaSystemBackdropType, &backdrop, sizeof(backdrop));
        }
    }
    if (extendFrame) {
        const DwmMargins margins{0, 0, 1, 0};
        extendFrame(hwnd, &margins);
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}

} // namespace apptheme
